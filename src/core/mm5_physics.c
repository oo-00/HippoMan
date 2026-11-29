/* mm5_physics.c -- Mega Man 5's moves against the terrain, transcribed
 * from the fixed bank.  See mm5_physics.h. */
#include "core/mm5_physics.h"

#include "core/mm5_objects.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))

/* ---- the platform objects ($ED8F-$EEAE) --------------------------------------- */

/* $EE4F: $10 = |Mega Man's X - slot y's| (low byte); returns the high
 * byte's difference (0: within a screen). */
static uint8_t plat_dx(Mm5Machine *m, uint8_t y)
{
    unsigned b = O(MM5_O_XLO, 0u) < O(MM5_O_XLO, y);
    uint8_t hi;
    R(0x10) = (uint8_t)(O(MM5_O_XLO, 0u) - O(MM5_O_XLO, y));
    hi = (uint8_t)(O(MM5_O_XHI, 0u) - O(MM5_O_XHI, y) - b);
    if ((unsigned)O(MM5_O_XHI, 0u) >= (unsigned)O(MM5_O_XHI, y) + b) { return hi; }
    R(0x10) = (uint8_t)((R(0x10) ^ 0xFFu) + 1u);
    return (uint8_t)((hi ^ 0xFFu) + (R(0x10) == 0u ? 1u : 0u));
}

/* $EE70: slot y's box ($12 high, $13 wide by $0408; less 2 high while he
 * slides, 4 more when he is below it), $11 = |his Y - its Y|; the carry:
 * he is below (or level). */
static int plat_dy(Mm5Machine *m, uint8_t y)
{
    uint8_t k = (uint8_t)(R(0x0408u + y) & 0x3Fu);
    int c;
    R(0x12) = RD(0xF0B1u + k);
    R(0x13) = RD(0xF0F1u + k);
    if (R(0x30) == 2u) { R(0x12) = (uint8_t)(R(0x12) - 2u); }
    c = O(MM5_O_YLO, 0u) >= O(MM5_O_YLO, y);
    R(0x11) = (uint8_t)(O(MM5_O_YLO, 0u) - O(MM5_O_YLO, y));
    if (!c) { R(0x11) = (uint8_t)((R(0x11) ^ 0xFFu) + 1u); }
    if (c && R(0x30) == 2u) { R(0x12) = (uint8_t)(R(0x12) - 4u); }
    return c;
}

int mm5_platform_vertical(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t s;
    if (!(O(MM5_O_FLAGS, x) & 0x80u) || O(MM5_O_YHI, x) != 0u) { return 0; }
    R(0x00) = y;
    R(0x73) = 0x17u;
    for (;;) {
        s = R(0x73);
        if (O(MM5_O_TYPE, s) != 0u && O(MM5_O_YHI, s) == 0u && !(O(MM5_O_FLAGS, s) & 0x04u) &&
            (O(MM5_O_FLAGS, s) & 0x03u) != 0u &&
            (!(O(MM5_O_FLAGS, s) & 0x01u) || (O(MM5_O_YSPEED, x) & 0x80u)) &&
            plat_dx(m, s) == 0u) {
            int below = plat_dy(m, s);
            if (!(below && (O(MM5_O_FLAGS, s) & 0x01u)) && R(0x10) < R(0x13) && R(0x12) >= R(0x11)) {
                R(0x11) = (uint8_t)(R(0x12) - R(0x11));
                if (R(0x11) >= 8u) { R(0x11) = 8u; }
                return 1;
            }
        }
        if (--R(0x73) == 0u) { break; }
    }
    return 0;
}

int mm5_platform_side(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t s;
    if (!(O(MM5_O_FLAGS, x) & 0x80u) || O(MM5_O_YHI, x) != 0u) { return 0; }
    R(0x00) = y;
    R(0x01) = 0x17u;
    for (;;) {
        s = R(0x01);
        if (O(MM5_O_TYPE, s) != 0u && O(MM5_O_TYPE, s) != 2u && O(MM5_O_YHI, s) == 0u &&
            !(O(MM5_O_FLAGS, s) & 0x04u) && (O(MM5_O_FLAGS, s) & 0x02u) &&
            plat_dx(m, s) == 0u) {
            (void)plat_dy(m, s);
            if (R(0x11) < R(0x12) && R(0x13) >= R(0x10)) {
                R(0x10) = (uint8_t)(R(0x13) - R(0x10));
                if (R(0x10) >= 8u) { R(0x10) = 8u; }
                return 1;
            }
        }
        if (--R(0x01) == 0u) { break; }
    }
    return 0;
}

/* $EF15 / $EF29 / $EF4A / $EF60: Mega Man put back out of the platform
 * (left, right by $10; up, down by $11); $02 = where he was less where he
 * is (low byte); returns the carry (he is back of where he was, or level),
 * *z the Z flag (low | high difference zero). */
static int plat_back(Mm5Machine *m, int *z)
{
    unsigned lo = R(0x02), b = lo < O(MM5_O_XLO, 0u);
    uint8_t hi;
    R(0x02) = (uint8_t)(lo - O(MM5_O_XLO, 0u));
    hi = (uint8_t)(R(0x03) - O(MM5_O_XHI, 0u) - b);
    *z = (hi | R(0x02)) == 0u;
    return (unsigned)R(0x03) >= (unsigned)O(MM5_O_XHI, 0u) + b;
}

static int plat_back_y(Mm5Machine *m, int *z)
{
    unsigned lo = R(0x02), b = lo < O(MM5_O_YLO, 0u);
    uint8_t hi;
    R(0x02) = (uint8_t)(lo - O(MM5_O_YLO, 0u));
    hi = (uint8_t)(R(0x03) - O(MM5_O_YHI, 0u) - b);
    *z = (hi | R(0x02)) == 0u;
    return (unsigned)R(0x03) >= (unsigned)O(MM5_O_YHI, 0u) + b;
}

static int plat_left(Mm5Machine *m, int *z)            /* $EF15 */
{
    unsigned lo = O(MM5_O_XLO, 0u);
    O(MM5_O_XLO, 0u) = (uint8_t)(lo - R(0x10));
    if (lo < R(0x10)) { --O(MM5_O_XHI, 0u); }
    return plat_back(m, z);
}

static int plat_right(Mm5Machine *m, int *z)           /* $EF29 */
{
    unsigned s = (unsigned)O(MM5_O_XLO, 0u) + R(0x10);
    O(MM5_O_XLO, 0u) = (uint8_t)s;
    if (s > 0xFFu) { ++O(MM5_O_XHI, 0u); }
    return plat_back(m, z);
}

int mm5_plat_up(Mm5Machine *m, int *z)                 /* $EF4A */
{
    unsigned lo = O(MM5_O_YLO, 0u);
    O(MM5_O_YLO, 0u) = (uint8_t)(lo - R(0x11));
    if (lo < R(0x11)) {                                /* SBC #$0F with the borrow */
        O(MM5_O_YLO, 0u) = (uint8_t)(O(MM5_O_YLO, 0u) - 0x10u);
        --O(MM5_O_YHI, 0u);
    }
    return plat_back_y(m, z);
}

int mm5_plat_down(Mm5Machine *m, int *z)               /* $EF60 */
{
    unsigned s = (unsigned)O(MM5_O_YLO, 0u) + R(0x11);
    O(MM5_O_YLO, 0u) = (uint8_t)s;
    if (s > 0xFFu) {
        ++O(MM5_O_YHI, 0u);
    } else if (O(MM5_O_YLO, 0u) >= 0xF0u) {
        O(MM5_O_YLO, 0u) = (uint8_t)(O(MM5_O_YLO, 0u) + 0x10u);   /* ADC #$0F with the CMP's carry */
        ++O(MM5_O_YHI, 0u);
    }
    return plat_back_y(m, z);
}

/* ---- out of a solid tile ($EEAF-$EEF7) ------------------------------------------ */

void mm5_snap_left(Mm5Machine *m, uint8_t x)
{
    unsigned lo;
    R(0x12) = (uint8_t)(R(0x12) & 0x0Fu);
    lo = O(MM5_O_XLO, x);
    O(MM5_O_XLO, x) = (uint8_t)(lo - R(0x12));
    if (lo < R(0x12)) { --O(MM5_O_XHI, x); }
}

void mm5_snap_right(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)((R(0x12) & 0x0Fu) ^ 0x0Fu) + 1u + O(MM5_O_XLO, x);
    O(MM5_O_XLO, x) = (uint8_t)s;
    if (s > 0xFFu) { ++O(MM5_O_XHI, x); }
}

/* ---- the moves ------------------------------------------------------------------- */

/* $E6F9 / $E738: the tiles right / left of slot x (probe y); a wall: put
 * back out of it, carry. */
static int right_tiles(Mm5Machine *m, uint8_t x, uint8_t y)
{
    (void)mm5_tiles_horizontal(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm5_snap_left(m, x);
    return 1;
}

static int left_tiles(Mm5Machine *m, uint8_t x, uint8_t y)
{
    (void)mm5_tiles_horizontal(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm5_snap_right(m, x);
    return 1;
}

/* $E771 / $E7A8: the tiles below / above slot x (probe y); solid: put
 * back out of it, carry. */
static int down_tiles(Mm5Machine *m, uint8_t x, uint8_t y)
{
    (void)mm5_tiles_vertical(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm5_snap_up(m, x);
    return 1;
}

static int up_tiles(Mm5Machine *m, uint8_t x, uint8_t y)
{
    (void)mm5_tiles_vertical(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm5_snap_down(m, x);
    return 1;
}

int mm5_move_right_probe(Mm5Machine *m, uint8_t x, uint8_t y)
{
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x20u);
    if (x == 0u) {
        R(0x02) = O(MM5_O_XLO, 0u);
        R(0x03) = O(MM5_O_XHI, 0u);
    }
    mm5_move_right(m, x);
    if (x == 0u && mm5_platform_side(m, x, y)) {       /* $E6E9: back out of it */
        int z, c = plat_left(m, &z);
        if (!c || z) { (void)right_tiles(m, x, y); }
        else         { (void)left_tiles(m, x, (uint8_t)(y + 1u)); }
        return 1;
    }
    return right_tiles(m, x, y);
}

int mm5_move_left_probe(Mm5Machine *m, uint8_t x, uint8_t y)
{
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
    if (x == 0u) {
        R(0x02) = O(MM5_O_XLO, 0u);
        R(0x03) = O(MM5_O_XHI, 0u);
    }
    mm5_move_left(m, x);
    if (x == 0u && mm5_platform_side(m, x, y)) {       /* $E72A */
        int z, c = plat_right(m, &z);
        if (c) { (void)left_tiles(m, x, y); }
        else   { (void)right_tiles(m, x, (uint8_t)(y - 1u)); }
        return 1;
    }
    return left_tiles(m, x, y);
}

int mm5_move_down_probe(Mm5Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) {
        R(0x02) = O(MM5_O_YLO, 0u);
        R(0x03) = O(MM5_O_YHI, 0u);
    }
    mm5_move_down_alt(m, x);
    if (x == 0u && mm5_platform_vertical(m, x, y)) {   /* $E761 */
        int z, c = mm5_plat_up(m, &z);
        if (!c || z) { (void)down_tiles(m, x, y); }
        else         { (void)up_tiles(m, x, (uint8_t)(y + 1u)); }
        return 1;
    }
    return down_tiles(m, x, y);
}

int mm5_move_up_probe(Mm5Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) {
        R(0x02) = O(MM5_O_YLO, 0u);
        R(0x03) = O(MM5_O_YHI, 0u);
    }
    mm5_move_up_alt(m, x);
    if (x == 0u && mm5_platform_vertical(m, x, y)) {   /* $E79A */
        int z, c = mm5_plat_down(m, &z);
        (void)z;
        if (c) { (void)up_tiles(m, x, y); }
        else   { (void)down_tiles(m, x, (uint8_t)(y - 1u)); }
        return 1;
    }
    return up_tiles(m, x, y);
}

int mm5_move_dir_x_probe(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a = (uint8_t)(O(MM5_O_DIR, x) & 3u);
    if (a == 0u) { return 0; }
    if (a & 1u) { return mm5_move_right_probe(m, x, y); }
    return mm5_move_left_probe(m, x, (uint8_t)(y + 1u));
}

int mm5_move_dir_y_probe(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a = (uint8_t)(O(MM5_O_DIR, x) & 0x0Cu);
    if (a == 0u) { return 0; }
    if (a & 4u) { return mm5_move_down_probe(m, x, y); }
    return mm5_move_up_probe(m, x, (uint8_t)(y + 1u));
}

void mm5_face_dir(Mm5Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(O(MM5_O_DIR, x) & 3u);
    if (a == 0u) { return; }
    O(MM5_O_FLAGS, x) = (uint8_t)((O(MM5_O_FLAGS, x) & 0xDFu) | ((a & 1u) << 5));
}

void mm5_spawn_offset(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t anim)
{
    static const uint16_t k_zero[] = {
        MM5_O_XFRAC, MM5_O_YFRAC, MM5_O_FLASH, MM5_O_VARA, MM5_O_VARB, MM5_O_VARC, MM5_O_VARD,
        MM5_O_VARE, MM5_O_VARF, MM5_O_VARG, MM5_O_SPAWN
    };
    unsigned s, i;
    int c;
    R(0x00) = x;
    R(0x02) = 0u;
    R(0x01) = RD(0xEB62u + R(0x10));
    if (R(0x01) & 0x80u) { R(0x02) = 0xFFu; }
    R(0x03) = RD(0xEBBCu + R(0x10));
    s = (unsigned)O(MM5_O_XLO, x) + R(0x01);
    O(MM5_O_XLO, y) = (uint8_t)s;
    O(MM5_O_XHI, y) = (uint8_t)(O(MM5_O_XHI, x) + R(0x02) + (s >> 8));
    O(MM5_O_YHI, y) = O(MM5_O_YHI, x);
    s = (unsigned)O(MM5_O_YLO, x) + R(0x03);
    O(MM5_O_YLO, y) = (uint8_t)s;
    c = s > 0xFFu;
    m->carry = c;                                      /* (the carry it leaves, Q6) */
    if (R(0x03) & 0x80u) {
        if (!c) {                                      /* SBC #$10 with the carry clear */
            O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) - 0x11u);
            m->carry = O(MM5_O_YHI, y) >= 1u;
            --O(MM5_O_YHI, y);
        }
    } else if (c || O(MM5_O_YLO, y) >= 0xF0u) {
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) + 0x10u);
        m->carry = O(MM5_O_YHI, y) == 0xFFu;
        ++O(MM5_O_YHI, y);
    }
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, x) & 0x60u);    /* $FEABD */
    for (i = 0u; i < sizeof k_zero / sizeof k_zero[0]; ++i) { R(k_zero[i] + y) = 0u; }
    mm5_anim_set(m, y, anim);
}
