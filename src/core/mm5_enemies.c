/* mm5_enemies.c -- Mega Man 5's spawner (bank $1B $988A), transcribed.
 * See mm5_enemies.h.  The enemies' routines are in mm5_enemies_crystal.c
 * (Crystal Man's stage's, bank $1D) and mm5_boss.c. */
#include "core/mm5_enemies.h"
#include "core/mm5_enemy_lib.h"

#include "core/mm5_objects.h"
#include "core/mm5_physics.h"
#include "core/mm5_stage.h"


/* The spawn tables (bank $1B), by id. */
#define SP_DISPLAY  0x9A42u
#define SP_TYPE     0x9AD2u
#define SP_FLAGS    0x9B62u
#define SP_ANIM     0x9BF2u
#define SP_LIFE     0x9C82u
#define SP_VARIANT  0x9D12u
#define SP_VFRAC    0x9DA2u
#define SP_VSPEED   0x9DAAu
#define FX_MAIN     0x9DB2u
#define FX_PALID    0x9DE2u
#define FX_PAL      0x9E12u
#define FX_CHR      0x9E56u
#define BITMASK     0xF2B2u

/* The stage's list (its bank at $A000). */
#define L_XHI       0xAA00u
#define L_XLO       0xAA80u
#define L_Y         0xAB00u
#define L_ID        0xAB80u

void mm5_face_player(Mm5Machine *m, uint8_t x)
{
    unsigned c;
    O(MM5_O_DIR, x) = 1u;
    c = O(MM5_O_XLO, x) >= O(MM5_O_XLO, 0u);
    if ((unsigned)O(MM5_O_XHI, x) >= (unsigned)O(MM5_O_XHI, 0u) + (c ? 0u : 1u)) { O(MM5_O_DIR, x) = 2u; }
}

int mm5_free_slot(Mm5Machine *m)
{
    uint8_t x;
    for (x = 8u; x != 0x18u; ++x) {
        if (O(MM5_O_TYPE, x) == 0u) { return x; }
    }
    return -1;
}

/* $1B9985: the background's CHR banks from the swap table (X), the CHR
 * animation off. */
static void chr_swap(Mm5Machine *m, uint8_t x)
{
    R(0xEA) = RD(FX_CHR + x);
    R(0xEB) = RD(FX_CHR + 1u + x);
    R(0x05D0) = 0u;
}

/* $1B9916: an effect, id & $3F. */
static void effect(Mm5Machine *m, uint8_t id)
{
    uint8_t y = (uint8_t)(id & 0x3Fu), x = RD(FX_MAIN + y), a;
    if (x & 0x80u) {                                   /* $1B9933: a CHR animation */
        R(0x05D0) = x;
        R(0x05D2) = 0u;
        R(0x05D1) = 0u;
        return;
    }
    if (x >= 0x10u) { chr_swap(m, x); return; }
    a = RD(FX_PALID + y);
    if (a & 0x80u) {                                   /* a palette animation on line X */
        R(0x05F0u + x) = a;
        R(0x05F4u + x) = 0u;
        R(0x05F8u + x) = 0u;
        return;
    }
    y = (uint8_t)(a << 2);                             /* $1B993F: three colours, once */
    R(0x0601u + x) = R(0x0621u + x) = RD(FX_PAL + 1u + y);
    R(0x0602u + x) = R(0x0622u + x) = RD(FX_PAL + 2u + y);
    R(0x0603u + x) = R(0x0623u + x) = RD(FX_PAL + 3u + y);
    x = (uint8_t)(x >> 2);
    R(0x05F0u + x) = 0u;
    R(0x18) = 0xFFu;
    x = RD(FX_PAL + y);
    if (x == 0u) { return; }
    if (!(x & 0x80u)) { chr_swap(m, x); return; }
    a = (uint8_t)(x & 0x3Fu);                          /* and the backdrop colour */
    R(0x0600) = a;
    R(0x0620) = a;
    R(0x0610) = a;
    R(0x0630) = a;
    R(0x18) = 0xFFu;
}

/* $1B9995: entry $06 made in a free slot of 8-23, unless out already or
 * taken for good. */
static void spawn_instance(Mm5Machine *m)
{
    uint8_t x, y, a, d;
    int f;
    for (x = 0x17u; x != 7u; --x) {
        if (R(0x06) == R(0x0438u + x)) { return; }
    }
    f = mm5_free_slot(m);
    if (f < 0) { return; }
    x = (uint8_t)f;
    R(0x07) = RD(BITMASK + (R(0x06) & 7u));
    if (R(0x0100u + (R(0x06) >> 3)) & R(0x07)) { return; }
    R(0x0438u + x) = R(0x06);
    y = R(0x06);
    O(MM5_O_XHI, x) = RD(L_XHI + y);
    O(MM5_O_XLO, x) = RD(L_XLO + y);
    O(MM5_O_YLO, x) = RD(L_Y + y);
    O(MM5_O_SPAWN, x) = RD(L_ID + y);
    y = O(MM5_O_SPAWN, x);
    d = RD(SP_DISPLAY + y);
    O(MM5_O_FLAGS, x) = (uint8_t)(d & 0x7Fu);
    O(MM5_O_TYPE, x) = RD(SP_TYPE + y);
    R(0x0408u + x) = RD(SP_FLAGS + y);
    mm5_anim_set(m, x, RD(SP_ANIM + y));
    mm5_face_player(m, x);
    O(MM5_O_LIFE, x) = RD(SP_LIFE + y);
    a = RD(SP_VARIANT + y);
    O(MM5_O_XSFRAC, x) = RD(SP_VFRAC + a);
    O(MM5_O_XSPEED, x) = RD(SP_VSPEED + a);
    mm5_speed_y_reset(m, x);
    O(MM5_O_YHI, x) = 0u;
    O(MM5_O_XFRAC, x) = 0u;
    O(MM5_O_YFRAC, x) = 0u;
    R(0x0588u + x) = 0u;
    O(MM5_O_HANDLER, x) = 0u;
    O(MM5_O_VARA, x) = 0u;
    O(MM5_O_VARB, x) = 0u;
    O(MM5_O_VARC, x) = 0u;
    O(MM5_O_VARD, x) = 0u;
    O(MM5_O_VARE, x) = 0u;
    O(MM5_O_VARF, x) = 0u;
    O(MM5_O_VARG, x) = 0u;
    if (!(d & 0x80u)) { mm5_face_dir(m, x); }
}

/* $1B990A: entry y. */
static void spawn_entry(Mm5Machine *m, uint8_t y)
{
    uint8_t id;
    R(0x06) = y;
    id = RD(L_ID + y);
    if (id >= 0xC0u) { effect(m, id); return; }
    spawn_instance(m);
}

/* WIDE SPAWN: entry y an effect (a palette, the CHR banks) not yet in the
 * ROM's window [cam, cam + 255]: it waits for the stock edge (the cursor
 * held there), so the stage's look changes where the ROM changes it. */
static int wide_effect_held(Mm5Machine *m, uint8_t y)
{
    long cam, ex;
    if (m->wide_spawn == 0u || RD(L_ID + y) < 0xC0u) { return 0; }
    cam = (long)R(0xF9) * 256L + R(0xFC);
    ex  = (long)RD(L_XHI + y) * 256L + RD(L_XLO + y);
    return ex < cam || ex > cam + 0xFFL;
}

void mm5_spawner(Mm5Machine *m)
{
    unsigned s;
    uint8_t y;
    R(0x02) = R(0xFC);                                 /* the screen's left edge $02/$03, right $04/$05 */
    s = (unsigned)R(0xFC) + 0xFFu;
    R(0x04) = (uint8_t)s;
    R(0x03) = R(0xF9);
    R(0x05) = (uint8_t)(R(0xF9) + (s >> 8));
    if (m->wide_spawn != 0u) {                         /* WIDE SPAWN: the view's edges (16-bit, the room's) */
        long cam = (long)R(0xF9) * 256L + R(0xFC), lo, hi, l, r;
        mm5_wide_window(m, &lo, &hi);
        l = cam + lo;
        r = cam + hi - 1L;
        if (l < 0L) { l = 0L; }
        if (r > 0xFFFFL) { r = 0xFFFFL; }
        R(0x02) = (uint8_t)l;
        R(0x03) = (uint8_t)(l >> 8);
        R(0x04) = (uint8_t)r;
        R(0x05) = (uint8_t)(r >> 8);
    }
    if (!(R(0xAC) & 1u)) {
        for (;;) {                                     /* $1B98A1: to the left */
            y = R(0xAE);
            if (y == 0u) { break; }
            if (RD(L_XHI - 1u + y) < R(0x03)) { break; }
            if (RD(L_XHI - 1u + y) == R(0x03) && RD(L_XLO - 1u + y) < R(0x02)) { break; }
            if (wide_effect_held(m, (uint8_t)(y - 1u))) { break; }
            spawn_entry(m, (uint8_t)(y - 1u));
            if (--R(0xAE) == 0u) { break; }
        }
        y = R(0xAD);                                   /* $1B98BD */
        while (y != 0u) {
            uint8_t a = RD(L_XHI - 1u + y);
            if (a < R(0x05)) { break; }
            if (a == R(0x05) && RD(L_XLO - 1u + y) < R(0x04)) { break; }
            --y;
        }
        R(0xAD) = y;
        return;
    }
    for (;;) {                                         /* $1B98D9: to the right */
        y = R(0xAD);
        if (R(0x05) < RD(L_XHI + y)) { break; }
        if (R(0x05) == RD(L_XHI + y) && R(0x04) < RD(L_XLO + y)) { break; }
        if (wide_effect_held(m, y)) { break; }
        spawn_entry(m, y);
        if (++R(0xAD) == 0u) { break; }
    }
    y = R(0xAE);                                       /* $1B98F2 */
    for (;;) {
        if (R(0x03) < RD(L_XHI + y)) { break; }
        if (R(0x03) == RD(L_XHI + y) && R(0x02) < RD(L_XLO + y)) { break; }
        if (++y == 0u) { break; }
    }
    R(0xAE) = y;
}

/* ---- helpers the routines share (the fixed bank) --------------------------- */

/* $FEC4A: turned about. */
void mm5_turn(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) ^ 0x20u);
}

/* $FE968: the Y speed applied (down if negative), then gravity. */
void mm5_gravity_process(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_YSPEED, x) & 0x80u) { mm5_speed_y_apply_down(m, x); }
    else                            { mm5_speed_y_apply_up(m, x); }
    mm5_gravity(m, x);
}

/* $FF207: $00 / $01 (8 bits): the quotient in $02, the remainder in $03. */
void mm5_divide8(Mm5Machine *m)
{
    int i;
    R(0x02) = 0u;
    R(0x03) = 0u;
    if ((R(0x00) | R(0x01)) == 0u) { return; }
    for (i = 0; i < 8; ++i) {
        unsigned c = R(0x02) >> 7;
        R(0x02) = (uint8_t)(R(0x02) << 1);
        {
            unsigned c2 = R(0x00) >> 7;
            R(0x00) = (uint8_t)((R(0x00) << 1) | c);
            c = c2;
        }
        R(0x03) = (uint8_t)((R(0x03) << 1) | c);
        if (R(0x03) >= R(0x01)) {
            R(0x03) = (uint8_t)(R(0x03) - R(0x01));
            ++R(0x02);
        }
    }
}

/* $FF297: slot x's spawn entry ($0438) taken for good (its bit at $0100). */
void mm5_take_for_good(Mm5Machine *m, uint8_t x)
{
    uint8_t e = R(0x0438u + x);
    R(0x00) = RD(BITMASK + (e & 7u));
    R(0x0100u + (e >> 3)) = (uint8_t)(R(0x0100u + (e >> 3)) | R(0x00));
}

/* ---- the explosion, the drops, the items (bank $1D) ------------------------- */

/* $1DAE8B / the pickups' refills: done, the slot emptied. */

/* $1DAEE0: energy $B0,X up a unit every 4 frames ($5A units, the game held
 * in frames of its own), to full; then $95 = 1, X = $A6. */
static void refill(Mm5Machine *m, uint8_t x)
{
    for (;;) {
        if (R(0xB0u + x) == 0x9Cu) { break; }
        ++R(0xB0u + x);
        mm5_sfx(m, 0x26u, x);
        (void)mm5_objects_frame(m, 0u);
        mm5_wait(m, 3u);
        if (--R(0x5A) == 0u) { break; }
    }
    R(0x95) = 1u;
    R(0x5A) = 0u;
}

/* $1DAE22: an item taken: its sound ($AEC7 by animation), the units ($5A,
 * $AEB8), the slot emptied, its routine ($AED6/$AEE5). */
static void item_take(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_ANIM, x), a;
    uint16_t h;
    a = RD(0xAEC7u + y);
    if (a != 0u) { mm5_sfx(m, a, x); }
    R(0x5A) = RD(0xAEB8u + y);
    R(0x00) = RD(0xAED6u + y);
    R(0x01) = RD(0xAEE5u + y);
    mm5_slot_delete(m, x);
    h = (uint16_t)(R(0x00) | (R(0x01) << 8));
    switch (h) {
    case 0xAEBA:                                       /* an E-tank ($BD) */
        if (R(0xBD) != 0x89u) { ++R(0xBD); }
        return;
    case 0xAEC4:                                       /* the M-tank ($BE) */
        if (R(0xBE) != 0x89u) { ++R(0xBE); }
        return;
    case 0xAECE:                                       /* a life ($BF) */
        if (R(0xBF) != 9u) { ++R(0xBF); }
        return;
    case 0xAED8:                                       /* energy */
        refill(m, 0u);
        return;
    case 0xAEDC:                                       /* the weapon's energy */
        if (R(0x32) == 0u) {
            R(0x95) = 1u;
            R(0x5A) = 0u;
            return;
        }
        refill(m, R(0x32));
        return;
    case 0xAF08:                                       /* a letter of Beat's name ($6D) */
        R(0x6D) = (uint8_t)(R(0x6D) | RD(0xF239u + y));
        if (R(0x6D) == 0xFFu) { R(0xBC) = 0x9Cu; }
        return;
    default:
        mm5_fault(m, 0x1D0000u | h);
        return;
    }
}

/* $1DADED (types $B6/$57, and $B7 landed): an item, shown; Mega Man
 * touching it takes it ($B6 for good, $57 counted in $5D); a dropped one
 * ($B7) goes after its time ($0480), flashing its last second. */
static void item(Mm5Machine *m, uint8_t x)
{
    uint8_t t;
    if (O(MM5_O_ANIM, x) == 0x73u && R(0xBE) != 0x80u) { mm5_slot_delete(m, x); return; }
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    if (R(0x30) < 6u && !mm5_touch(m, x)) {
        t = O(MM5_O_TYPE, x);
        if (t == 0xB6u) {
            mm5_take_for_good(m, x);
        } else if (t == 0x57u) {
            ++R(0x5D);
        }
        item_take(m, x);
        return;
    }
    if (O(MM5_O_TYPE, x) != 0xB7u) { return; }       /* $1DAE42 */
    --O(MM5_O_VARB, x);
    if (O(MM5_O_VARB, x) == 0u) { mm5_slot_delete(m, x); return; }
    if (O(MM5_O_VARB, x) < 0x3Cu) { O(MM5_O_FLASH, x) = O(MM5_O_VARB, x); }
}

/* $1DADCC (type $B7): a dropped item falls (probe $0468) and slides to a
 * stop; landed, it is an item ($ADED). */
static void item_drop(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    int c;
    if (mm5_fall(m, x, &y)) {
        R(0x0588u + x) = 0xEDu;
        O(MM5_O_HANDLER, x) = 0xADu;
    }
    c = mm5_move_dir_x_probe(m, x, 0x2Au);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);   /* $8526 */
    if (c) { O(MM5_O_DIR, x) = 0u; }
    item(m, x);
}

/* $1DAE59 (type $B8): an enemy's explosion; at its frame 4 (no boss on)
 * the drop is rolled -- 0-49 against $AF1B: an item ($AF20), or nothing. */
static void explosion(Mm5Machine *m, uint8_t x)
{
    unsigned s, c = 1u;                                /* (the CMP #$04's carry) */
    int y;
    if (O(MM5_O_FRAME, x) != 4u || (R(0x2F) & 0x80u)) { return; }
    s = (unsigned)R(0xE6) + R(0xE7) + c;               c = s >> 8;
    s = (uint8_t)s + (unsigned)R(0x00) + c;            c = s >> 8;
    s = (uint8_t)s - (unsigned)R(0x9D) - (1u - c);     c = s <= 0xFFu;
    R(0xE6) = (uint8_t)s;
    s = (uint8_t)s + (unsigned)R(0x01) + c;            c = s >> 8;
    s = (uint8_t)s - (unsigned)R(0xE5) - (1u - c);     c = s <= 0xFFu;
    s = (uint8_t)s + (unsigned)R(0x92) + c;
    R(0xE7) = (uint8_t)s;
    R(0x00) = (uint8_t)s;
    R(0x01) = 0x32u;
    mm5_divide8(m);
    for (y = 4; y >= 0; --y) {
        if (R(0x03) < RD(0xAF1Bu + (unsigned)y)) { break; }
    }
    if (y < 0) { mm5_slot_delete(m, x); return; }
    mm5_anim_set(m, x, RD(0xAF20u + (unsigned)y));
    R(0x0408u + x) = 0u;
    O(MM5_O_DIR, x) = 0u;
    O(MM5_O_VARA, x) = RD(0xAF25u + (unsigned)y);
    O(MM5_O_VARB, x) = 0xFFu;
    mm5_speed_y_reset(m, x);
    O(MM5_O_TYPE, x) = 0xB7u;
    R(0x0588u + x) = 0xCCu;
    O(MM5_O_HANDLER, x) = 0xADu;
}

/* $1DA54D: slot x made a burst (type 1, animation $42) with a sound. */
void mm5_burst(Mm5Machine *m, uint8_t x)
{
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 1u;
    mm5_sfx(m, 0x2Bu, x);
    mm5_anim_set(m, x, 0x42u);
}

/* $FEC94: |Mega Man's X - slot x's| (the low byte); *c the carry (he is
 * right of it). */
uint8_t mm5_distance_to_player(Mm5Machine *m, uint8_t x, int *c)
{
    uint8_t a = (uint8_t)(O(MM5_O_XLO, 0u) - O(MM5_O_XLO, x));
    unsigned b = O(MM5_O_XLO, 0u) < O(MM5_O_XLO, x);
    *c = (unsigned)O(MM5_O_XHI, 0u) >= (unsigned)O(MM5_O_XHI, x) + b;
    if (!*c) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return mm5_wide_dist(m, a, ((long)O(MM5_O_XHI, 0u) * 256L + O(MM5_O_XLO, 0u)) -
                               ((long)O(MM5_O_XHI, x) * 256L + O(MM5_O_XLO, x)));   /* (WIDE SPAWN: capped) */
}

/* $FEC76: |Mega Man's Y - slot x's|; *c the carry (he is below it). */
uint8_t mm5_vdistance_to_player(Mm5Machine *m, uint8_t x, int *c)
{
    uint8_t a = (uint8_t)(O(MM5_O_YLO, 0u) - O(MM5_O_YLO, x));
    *c = O(MM5_O_YLO, 0u) >= O(MM5_O_YLO, x);
    if (!*c) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return a;
}

/* $FECC4: the angle (0-15, $FED2B) from slot y to slot x -- by the
 * quadrant and how steep ($00 the smaller distance, $01 the larger, $02 the
 * slope); Y the table's index. */
uint8_t mm5_angle_from(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a, k;
    unsigned b;
    int c;
    R(0x00) = O(MM5_O_YLO, y);
    R(0x01) = O(MM5_O_XLO, y);
    R(0x02) = O(MM5_O_XHI, y);
    k = 0u;
    c = R(0x00) >= O(MM5_O_YLO, x);
    a = (uint8_t)(R(0x00) - O(MM5_O_YLO, x));
    if (!c) { a = (uint8_t)((a ^ 0xFFu) + 1u); k = 4u; }
    R(0x00) = a;
    b = R(0x01) < O(MM5_O_XLO, x);
    a = (uint8_t)(R(0x01) - O(MM5_O_XLO, x));
    c = (unsigned)R(0x02) >= (unsigned)O(MM5_O_XHI, x) + b;
    if (!c) { a = (uint8_t)((a ^ 0xFFu) + 1u); k = (uint8_t)(k + 2u); }
    a = mm5_wide_dist(m, a, ((long)R(0x02) * 256L + R(0x01)) -
                            ((long)O(MM5_O_XHI, x) * 256L + O(MM5_O_XLO, x)));   /* (WIDE SPAWN: capped) */
    R(0x01) = a;
    if (a < R(0x00)) {
        R(0x01) = R(0x00);
        R(0x00) = a;
        ++k;
    }
    R(0x02) = 0u;
    a = (uint8_t)(R(0x01) >> 2);
    if (a < R(0x00)) {
        ++R(0x02);
        a = (uint8_t)(a << 1);
        if (a < R(0x00)) { ++R(0x02); }
    }
    return RD(0xED2Bu + (uint8_t)((uint8_t)(k << 2) + R(0x02)));
}

uint8_t mm5_angle_to_player(Mm5Machine *m, uint8_t x) { return mm5_angle_from(m, x, 0u); }

/* $FE9E1: the Y speed plus $A1 (gravity turned over), capped at 7 up. */
void mm5_gravity_up(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)O(MM5_O_YSFRAC, x) + R(0xA1);
    O(MM5_O_YSFRAC, x) = (uint8_t)s;
    O(MM5_O_YSPEED, x) = (uint8_t)(O(MM5_O_YSPEED, x) + (s >> 8));
    if (!(O(MM5_O_YSPEED, x) & 0x80u) && O(MM5_O_YSPEED, x) >= 7u) {
        O(MM5_O_YSPEED, x) = 7u;
        O(MM5_O_YSFRAC, x) = 0u;
    }
}

static void handler(Mm5Machine *m, uint8_t x, uint16_t h)
{
    R(0x0588u + x) = (uint8_t)h;
    O(MM5_O_HANDLER, x) = (uint8_t)(h >> 8);
}

/* ---- Eddie (type $22, $1DACC2): an item, once a stage ($5D) ---------------- */

/* $1DADB1: off up the screen. */
static void eddie_off(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    mm5_gravity_up(m, x);
    mm5_move_up_alt(m, x);
    if (O(MM5_O_YHI, x) != 0u) { mm5_slot_delete(m, x); }
}

/* $1DAD7C: waiting ($0468), then his leaving pose ($09). */
static void eddie_wait(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) {
        O(MM5_O_TIMER, x) = 0u;
        if (--O(MM5_O_VARA, x) != 0u) { return; }
        mm5_anim_set(m, x, 0x09u);
    }
    if (O(MM5_O_TIMER, x) != 2u || O(MM5_O_FRAME, x) != 2u) { return; }
    handler(m, x, 0xADB1u);
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 0u;
    ++O(MM5_O_FRAME, x);
    eddie_off(m, x);
}

/* $1DAD02: his head opens; at frame 3 the item (type $57, $ADC4 by a
 * random roll) out; at 5, a wait. */
static void eddie_open(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    unsigned s;
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    if (O(MM5_O_FRAME, x) == 3u) {                     /* $AD2C */
        R(0x0F) = x;
        for (y = 8u; y != 0x18u; ++y) {
            if (O(MM5_O_TYPE, y) == 0u) { break; }
        }
        if (y == 0x18u) { return; }
        O(MM5_O_TYPE, y) = 0x57u;
        R(0x0408u + y) = 0u;
        O(MM5_O_LIFE, y) = 0u;
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_YSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 1u;
        O(MM5_O_YSPEED, y) = 4u;
        O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
        R(0x0438u + y) = R(0x0438u + x);
        s = (unsigned)R(0xE5) + R(0xE7);               /* (the carry clear: $FF17D) */
        R(0xE7) = (uint8_t)s;
        mm5_spawn_at(m, x, y, RD(0xADC4u + (s & 7u)));
        O(MM5_O_VARA, y) = 0x23u;
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) - 0x0Cu);
        return;
    }
    if (O(MM5_O_FRAME, x) != 5u) { return; }
    O(MM5_O_VARA, x) = 0x50u;
    handler(m, x, 0xAD7Cu);
    mm5_anim_set(m, x, 0x07u);
    ++O(MM5_O_FRAME, x);
}

/* $1DACDB: he walks (turning at walls) till Mega Man is within $20. */
static void eddie_walk(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x21u;
    int c;
    if (!mm5_fall(m, x, &y)) { return; }
    if (mm5_move_dir_x_probe(m, x, 0x28u)) { mm5_turn(m, x); }
    if (mm5_distance_to_player(m, x, &c) >= 0x20u) { return; }
    handler(m, x, 0xAD02u);
    mm5_anim_set(m, x, 0x08u);
    eddie_open(m, x);
}

static void eddie(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    handler(m, x, 0xACDBu);
    if (R(0x5D) != 0u) { mm5_slot_delete(m, x); return; }
    eddie_walk(m, x);
}

/* $1DBA3B (type $4D): a piece of the weapon won, flying in to him: legs
 * of $BA75 frames, each turned a step ($0480, speed row $30, doubled),
 * $0498 legs. */
static void weapon_piece(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) == 0u) {
        uint8_t y;
        if (--O(MM5_O_VARC, x) == 0u) { mm5_slot_delete(m, x); return; }
        --O(MM5_O_VARB, x);
        mm5_speed_dir(m, x, (uint8_t)(O(MM5_O_VARB, x) & 0x0Fu), 0x30u);
        O(MM5_O_XSPEED, x) = (uint8_t)((O(MM5_O_XSPEED, x) << 1) | (O(MM5_O_XSFRAC, x) >> 7));
        O(MM5_O_XSFRAC, x) = (uint8_t)(O(MM5_O_XSFRAC, x) << 1);
        O(MM5_O_YSPEED, x) = (uint8_t)((O(MM5_O_YSPEED, x) << 1) | (O(MM5_O_YSFRAC, x) >> 7));
        O(MM5_O_YSFRAC, x) = (uint8_t)(O(MM5_O_YSFRAC, x) << 1);
        y = O(MM5_O_VARC, x);
        O(MM5_O_VARA, x) = RD(0xBA75u + y);
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    --O(MM5_O_VARA, x);
}

/* $1DB472 (type $46): a shot turned away, off the screen. */
static void turned_shot(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (O(MM5_O_YHI, x) != 0u) { mm5_slot_delete(m, x); }
}

/* ---- helpers the stages share (mm5_enemy_lib.h) ------------------------------ */

void mm5_catapult(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t a)
{
    O(MM5_O_YSFRAC, x) = RD(0x857Eu + y);
    O(MM5_O_YSPEED, x) = RD(0x8580u + y);
    y = (uint8_t)(y << 2);
    if (a < 0x80u) {
        ++y;
        if (a < 0x50u) {
            ++y;
            if (a < 0x20u) { ++y; }
        }
    }
    O(MM5_O_XSFRAC, x) = RD(0x8582u + y);
    O(MM5_O_XSPEED, x) = RD(0x858Au + y);
}

void mm5_divide16(Mm5Machine *m, uint8_t x)
{
    int i;
    R(0x06) = 0u;
    R(0x07) = 0u;
    if ((R(0x00) | R(0x01) | R(0x02) | R(0x03)) == 0u) {
        R(0x04) = 0u;
        R(0x05) = 0u;
        return;
    }
    R(0x09) = x;
    for (i = 0; i < 16; ++i) {
        unsigned c = R(0x06) >> 7, c2, b;
        uint8_t lo, hi;
        R(0x06) = (uint8_t)(R(0x06) << 1);
        c2 = R(0x00) >> 7; R(0x00) = (uint8_t)((R(0x00) << 1) | c); c = c2;
        c2 = R(0x01) >> 7; R(0x01) = (uint8_t)((R(0x01) << 1) | c); c = c2;
        R(0x07) = (uint8_t)((R(0x07) << 1) | c);
        lo = (uint8_t)(R(0x01) - R(0x02));
        b = R(0x01) < R(0x02);
        hi = (uint8_t)(R(0x07) - R(0x03) - b);
        m->carry = (unsigned)R(0x07) >= (unsigned)R(0x03) + b;   /* (the last one kept) */
        if (m->carry) {
            R(0x01) = lo;
            R(0x07) = hi;
            ++R(0x06);
        }
    }
    R(0x04) = R(0x06);
    R(0x05) = R(0x00);
}

void mm5_jump_at(Mm5Machine *m, uint8_t x, uint8_t y)
{
    O(MM5_O_YSFRAC, x) = RD(0x85B7u + y);
    O(MM5_O_YSPEED, x) = RD(0x85BBu + y);
    R(0x03) = RD(0x85BFu + y);
    R(0x00) = 0u;
    R(0x02) = 0u;
    mm5_divide16(m, x);
    O(MM5_O_XSFRAC, x) = R(0x04);
    O(MM5_O_XSPEED, x) = R(0x05);
}

uint8_t mm5_home_turn(Mm5Machine *m, uint8_t x) { return mm5_home_turn_to(m, x, 0u); }

uint8_t mm5_home_turn_to(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a;
    R(0x00) = mm5_angle_from(m, x, y);
    a = (uint8_t)(((uint8_t)(O(MM5_O_VARD, x) + 8u) & 0x0Fu) - R(0x00));
    a = (uint8_t)(a & 0x0Fu);
    if (a != 8u) {
        if (a > 8u) {
            --O(MM5_O_VARD, x);
        } else if (++O(MM5_O_VARD, x) == 0u) {
            --O(MM5_O_VARD, x);
        }
    }
    O(MM5_O_VARD, x) = (uint8_t)(O(MM5_O_VARD, x) & 0x0Fu);
    a = O(MM5_O_VARD, x);
    O(MM5_O_DIR, x) = RD(0xED4Bu + a);
    return a;
}

void mm5_move_keep(Mm5Machine *m, uint8_t x)
{
    uint8_t f = O(MM5_O_FLAGS, x);
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    O(MM5_O_FLAGS, x) = f;
}

/* ---- the dispatch ----------------------------------------------------------- */

static const Mm5RoutineAt k_routines[] = {
    { 0x1Du, 0xADCCu, item_drop },
    { 0x1Du, 0xADEDu, item },
    { 0x1Du, 0xAE59u, explosion },
    { 0x1Du, 0xACC2u, eddie },
    { 0x1Du, 0xACDBu, eddie_walk },
    { 0x1Du, 0xAD02u, eddie_open },
    { 0x1Du, 0xAD7Cu, eddie_wait },
    { 0x1Du, 0xADB1u, eddie_off },
    { 0x1Du, 0xB472u, turned_shot },
    { 0x1Du, 0xBA3Bu, weapon_piece },
};

/* Each stage's file (mm5_<stage>.c), then the bosses' (mm5_boss.c). */
typedef int (*Mm5StageRoutines)(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
static const Mm5StageRoutines k_stages[] = {
    mm5_crystal_routine, mm5_stone_routine, mm5_napalm_routine, mm5_gyro_routine,
    mm5_star_routine, mm5_charge_routine, mm5_wave_routine, mm5_gravity_routine, mm5_weapons_routine,
    mm5_dark_routine, mm5_wily_routine,
    mm5_boss_routine,
};

int mm5_enemy_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    unsigned i;
    uint8_t b = h >= 0xA000u ? bank : 0x1Cu;
    for (i = 0u; i < sizeof k_routines / sizeof k_routines[0]; ++i) {
        if (k_routines[i].bank == b && k_routines[i].addr == h) {
            k_routines[i].fn(m, x);
            return 0;
        }
    }
    if (h == 0x9F0Au && b == 0x1Cu) { return 0; }      /* an RTS */
    for (i = 0u; i < sizeof k_stages / sizeof k_stages[0]; ++i) {
        if (k_stages[i](m, x, b, h) == 0) { return 0; }
    }
    mm5_fault(m, ((uint32_t)b << 16) | h);
    return -1;
}
