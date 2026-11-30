/* mm5_objects.c -- Mega Man 5's object slots, movement and sprite renderer,
 * transcribed from the fixed bank ($1EDF5E-$1FE312, $1FE8E6-$1FEAF4,
 * $1FEEDD-$1FEF14, $1FF34A-$1FF3BE, $1FF470).  See mm5_objects.h. */
#include "core/mm5_objects.h"

#include "core/mm5_enemies.h"
#include "core/mm5_player.h"
#include "core/mm5_stage.h"
#include "core/mm5_camera.h"
#include "core/mm5_game.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O(arr, x) R((arr) + (x))

/* $FEA98 */
void mm5_anim_set(Mm5Machine *m, uint8_t x, uint8_t anim)
{
    O(MM5_O_ANIM, x) = anim;
    O(MM5_O_FRAME, x) = 0u;
    O(MM5_O_TIMER, x) = 0u;
}

/* $FEAA4 */
void mm5_spawn_at(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t anim)
{
    static const uint16_t k_zero[] = {
        MM5_O_XFRAC, MM5_O_YFRAC, MM5_O_FLASH, MM5_O_VARA, MM5_O_VARB, MM5_O_VARC, MM5_O_VARD,
        MM5_O_VARE, MM5_O_VARF, MM5_O_VARG, MM5_O_SPAWN
    };
    unsigned i;
    O(MM5_O_XLO, y) = O(MM5_O_XLO, x);
    O(MM5_O_XHI, y) = O(MM5_O_XHI, x);
    O(MM5_O_YLO, y) = O(MM5_O_YLO, x);
    O(MM5_O_YHI, y) = O(MM5_O_YHI, x);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, x) & 0x60u);
    for (i = 0u; i < sizeof k_zero / sizeof k_zero[0]; ++i) { R(k_zero[i] + y) = 0u; }
    mm5_anim_set(m, y, anim);
}

/* $FF470 */
void mm5_speed_dir(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t a)
{
    R(0x00) = y;
    R(0x01) = a;
    O(MM5_O_DIR, x) = RD(0xED4Bu + y);
    y = (uint8_t)((R(0x00) & 7u) | R(0x01));
    O(MM5_O_XSFRAC, x) = RD(0xF49Eu + y);
    O(MM5_O_XSPEED, x) = RD(0xF4EEu + y);
    y ^= 4u;
    O(MM5_O_YSFRAC, x) = RD(0xF49Eu + y);
    O(MM5_O_YSPEED, x) = RD(0xF4EEu + y);
}

/* ---- movement ---------------------------------------------------------------- */

void mm5_move_right(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)O(MM5_O_XFRAC, x) + O(MM5_O_XSFRAC, x);
    O(MM5_O_XFRAC, x) = (uint8_t)s;
    s = (unsigned)O(MM5_O_XLO, x) + O(MM5_O_XSPEED, x) + (s >> 8);
    O(MM5_O_XLO, x) = (uint8_t)s;
    if (s > 0xFFu) { ++O(MM5_O_XHI, x); }
}

void mm5_move_left(Mm5Machine *m, uint8_t x)
{
    unsigned b = O(MM5_O_XFRAC, x) < O(MM5_O_XSFRAC, x);
    unsigned lo;
    O(MM5_O_XFRAC, x) = (uint8_t)(O(MM5_O_XFRAC, x) - O(MM5_O_XSFRAC, x));
    lo = O(MM5_O_XLO, x);
    O(MM5_O_XLO, x) = (uint8_t)(lo - O(MM5_O_XSPEED, x) - b);
    if (lo < (unsigned)O(MM5_O_XSPEED, x) + b) { --O(MM5_O_XHI, x); }
}

/* $FE92A: Y += speed; 240 and on wrap to the screen below. */
void mm5_move_down_alt(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)O(MM5_O_YFRAC, x) + O(MM5_O_YSFRAC, x);
    uint8_t a;
    O(MM5_O_YFRAC, x) = (uint8_t)s;
    a = (uint8_t)(O(MM5_O_YLO, x) + O(MM5_O_YSPEED, x) + (s >> 8));
    O(MM5_O_YLO, x) = a;
    if (a >= 0xF0u) {
        O(MM5_O_YLO, x) = (uint8_t)(a + 0x10u);        /* ADC #$0F with the CMP's carry */
        ++O(MM5_O_YHI, x);
    }
}

/* $FE94A / $FE999: Y -= speed; past the top wraps to the screen above. */
static void y_sub(Mm5Machine *m, uint8_t x)
{
    unsigned b = O(MM5_O_YFRAC, x) < O(MM5_O_YSFRAC, x);
    unsigned lo = O(MM5_O_YLO, x);
    O(MM5_O_YFRAC, x) = (uint8_t)(O(MM5_O_YFRAC, x) - O(MM5_O_YSFRAC, x));
    O(MM5_O_YLO, x) = (uint8_t)(lo - O(MM5_O_YSPEED, x) - b);
    if (lo < (unsigned)O(MM5_O_YSPEED, x) + b) {       /* BCS not taken: SBC #$0F with the borrow */
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 0x10u);
        --O(MM5_O_YHI, x);
    }
}

void mm5_move_up_alt(Mm5Machine *m, uint8_t x) { y_sub(m, x); }
void mm5_speed_y_apply_up(Mm5Machine *m, uint8_t x) { y_sub(m, x); }

/* $FE979: Y -= speed (a negative speed: down); 240 and on wrap. */
void mm5_speed_y_apply_down(Mm5Machine *m, uint8_t x)
{
    unsigned b = O(MM5_O_YFRAC, x) < O(MM5_O_YSFRAC, x);
    uint8_t a;
    O(MM5_O_YFRAC, x) = (uint8_t)(O(MM5_O_YFRAC, x) - O(MM5_O_YSFRAC, x));
    a = (uint8_t)(O(MM5_O_YLO, x) - O(MM5_O_YSPEED, x) - b);
    O(MM5_O_YLO, x) = a;
    if (a >= 0xF0u) {
        O(MM5_O_YLO, x) = (uint8_t)(a + 0x10u);
        ++O(MM5_O_YHI, x);
    }
}

/* $FE9B7: the speed less $A1 (gravity), capped at -7 */
void mm5_gravity(Mm5Machine *m, uint8_t x)
{
    unsigned b;
    uint8_t a;
    if (R(0x52) != 0u && x == 0u) { return; }
    b = O(MM5_O_YSFRAC, x) < R(0xA1);
    O(MM5_O_YSFRAC, x) = (uint8_t)(O(MM5_O_YSFRAC, x) - R(0xA1));
    a = (uint8_t)(O(MM5_O_YSPEED, x) - b);
    O(MM5_O_YSPEED, x) = a;
    if ((a & 0x80u) && a < 0xF9u) {
        O(MM5_O_YSPEED, x) = 0xF9u;
        O(MM5_O_YSFRAC, x) = 0u;
    }
}

void mm5_speed_y_reset(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 0xFFu;
}

void mm5_speed_y_one(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 1u;
}

void mm5_move_dir_x(Mm5Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(O(MM5_O_DIR, x) & 3u);
    if (a == 0u) { return; }
    if (a & 1u) {
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x20u);
        mm5_move_right(m, x);
    } else {
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
        mm5_move_left(m, x);
    }
}

void mm5_move_dir_y(Mm5Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(O(MM5_O_DIR, x) & 0x0Cu);
    if (a == 0u) { return; }
    if (a & 4u) { mm5_move_down_alt(m, x); }
    else        { mm5_move_up_alt(m, x); }
}

/* $FEEDD: down to the tile's bottom edge ($11's low nibble). */
void mm5_snap_down(Mm5Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(((R(0x11) & 0x0Fu) ^ 0x0Fu) + O(MM5_O_YLO, x));
    O(MM5_O_YLO, x) = a;
    if (a >= 0xF0u) {
        O(MM5_O_YLO, x) = (uint8_t)(a + 0x10u);
        ++O(MM5_O_YHI, x);
    }
}

/* $FEEF7: up by $11's low nibble ($11 kept). */
void mm5_snap_up(Mm5Machine *m, uint8_t x)
{
    uint8_t keep = R(0x11), lo;
    R(0x11) = (uint8_t)(R(0x11) & 0x0Fu);
    lo = O(MM5_O_YLO, x);
    O(MM5_O_YLO, x) = (uint8_t)(lo - R(0x11));
    if (lo < R(0x11)) {                                /* SBC #$0F with the borrow */
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 0x10u);
        --O(MM5_O_YHI, x);
    }
    R(0x11) = keep;
}

/* ---- WIDE SPAWN (mm5_machine.h; docs/WIDESCREEN_PLAN.md §5) --------------------- */

void mm5_wide_window(const Mm5Machine *m, long *lo, long *hi)
{
    const uint8_t *ram = m->ram;
    long     w = m->wide_spawn, cam, first, last;
    *lo = 0L;
    *hi = 256L;
    if (w == 0L) { return; }
    if (ram[0x26] >= 0x10u || ram[0x46] != 0u || (ram[0x29] & 0xC0u) != 0u) { return; }
    cam   = (long)ram[0xF9] * 256L + ram[0xFC];
    first = (long)(uint8_t)(ram[0xF9] - ram[0x2B]);
    last  = first + ram[0x2A];
    first = first * 256L - cam;                       /* the room's ends, on the screen */
    last  = (last + 1L) * 256L - cam;
    *lo = -w > first ? -w : first;
    *hi = 256L + w < last ? 256L + w : last;
    if (*lo > 0L) { *lo = 0L; }                       /* never narrower than the ROM's */
    if (*hi < 256L) { *hi = 256L; }
}

uint8_t mm5_wide_dist(const Mm5Machine *m, uint8_t stock, long d16)
{
    if (m->wide_spawn == 0u) { return stock; }
    if (d16 < 0L) { d16 = -d16; }
    return d16 > 0xFFL ? 0xFFu : (uint8_t)d16;
}

/* ---- the sprite renderer ---------------------------------------------------- */

/* ---- the "no flicker" spill (mm3_video.h) ------------------------------------
 * With mm3_video_nolimit on, the sprites the ROM's emit drops at a full OAM
 * ($9F wrapped to 0) go to m->spill instead: the same emit over locals, so
 * nothing in RAM (nor the Y the routines hand back) moves. */

/* $FE27E's bar from line y_line down to $18. */
static void spill_bar(Mm5Machine *m, uint8_t y_line, uint8_t left, uint8_t attr, uint8_t xpos)
{
    if (!mm3_video_nolimit) { return; }
    for (;;) {
        uint8_t y = 4u;
        if (left < 4u) { y = left; left = 0u; } else { left = (uint8_t)(left - 4u); }
        mm3_spill_add(&m->spill, &m->ram[0x200], y_line, (uint8_t)(y | 0x60u), attr, xpos);
        if (y_line == 0x18u) { break; }
        y_line = (uint8_t)(y_line - 8u);
    }
}

/* $FE14E's emit loop from part index y with c ($04) parts to go after this
 * one; $10-$13 as the ROM's loop reads them, $07 a local. */
static void spill_parts(Mm5Machine *m, unsigned p, unsigned off, uint8_t y, uint8_t c)
{
    if (!mm3_video_nolimit) { return; }
    for (;;) {
        unsigned s;
        uint8_t d, yy, tile, attr;
        int hide;
        ++y;
        tile = RD(p + y);
        d = RD(off + y);
        if (R(0x10) & 0x80u) { d = (uint8_t)(0xF8u - d); }
        s = (unsigned)R(0x12) + d;
        yy = (uint8_t)s;
        hide = (d & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
        ++y;
        if (!hide) {
            attr = (uint8_t)((RD(p + y) ^ R(0x10)) | R(0x11));
            d = RD(off + y);
            if (R(0x10) & 0x40u) { d = (uint8_t)(0xF8u - d); }
            s = (unsigned)R(0x13) + d;
            hide = (d & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
            if (m->wide_spawn != 0u) {                 /* WIDE SPAWN: the 16-bit X, the window's pieces */
                long px = (long)m->wide_sx + (int8_t)d;
                hide = px < 0L || px > 0xFFL;
            }
            if (!hide) { mm3_spill_add(&m->spill, &m->ram[0x200], yy, tile, attr, (uint8_t)s); }
        }
        if ((int8_t)--c < 0) { return; }
    }
}

/* $FE27E: energy bar X (0-2: $2D,x = $80 | the energy's zero-page index;
 * bar 2 the boss's, $0450 of slot $56). */
static uint8_t hp_bar(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t o;
    if (!(R(0x2Du + x) & 0x80u)) { return y; }
    y = (uint8_t)(R(0x2Du + x) & 0x7Fu);
    R(0x00) = (uint8_t)(R(0x00B0u + y) & 0x7Fu);
    if (x == 2u) {
        y = R(0x56);
        R(0x00) = O(MM5_O_LIFE, y);
    }
    R(0x01) = RD(0xE2E1u + x);
    R(0x02) = RD(0xE2E4u + x);
    o = R(0x9F);
    if (o != 0u) {
        R(0x03) = 0x48u;
        for (;;) {
            uint8_t a;
            R(0x0200u + o) = R(0x03);
            R(0x0203u + o) = R(0x02);
            R(0x0202u + o) = R(0x01);
            y = 4u;
            a = (uint8_t)(R(0x00) - 4u);
            if (R(0x00) < 4u) { y = R(0x00); a = 0u; }
            R(0x00) = a;
            R(0x0201u + o) = (uint8_t)(y | 0x60u);
            o = (uint8_t)(o + 4u);
            if (o == 0u) {
                if (R(0x03) != 0x18u) { spill_bar(m, (uint8_t)(R(0x03) - 8u), R(0x00), R(0x01), R(0x02)); }
                break;
            }
            R(0x03) = (uint8_t)(R(0x03) - 8u);
            if (R(0x03) == 0x10u) { break; }
        }
    } else {
        spill_bar(m, 0x48u, R(0x00), R(0x01), R(0x02));
    }
    R(0x9F) = o;
    return y;
}

static uint8_t bars_forward(Mm5Machine *m, uint8_t y)
{
    R(0x10) = 0u;
    do { y = hp_bar(m, R(0x10), y); ++R(0x10); } while (R(0x10) != 3u);
    return y;
}

static uint8_t bars_backward(Mm5Machine *m, uint8_t y)
{
    R(0x10) = 2u;
    do { y = hp_bar(m, R(0x10), y); --R(0x10); } while (!(R(0x10) & 0x80u));
    return y;
}

/* $FE2E7: ten fixed sprites (their Y less $76). */
static void fixed_sprites(Mm5Machine *m)
{
    unsigned x;
    for (x = 0u; x != 0x28u; x += 4u) {
        uint8_t a = RD(0xE313u + x);
        if (a < R(0x76)) { a = (uint8_t)(a - R(0x76) - 0x10u); }   /* SBC #$0F with the borrow */
        else             { a = (uint8_t)(a - R(0x76)); }
        R(0x0200u + x) = a;
        R(0x0201u + x) = RD(0xE314u + x);
        R(0x0202u + x) = RD(0xE315u + x);
        R(0x0203u + x) = RD(0xE316u + x);
    }
    R(0x9F) = 0x28u;
}

/* $FE208: palettes 1-3 (or 2-4, type $4F and on) from the fade's copy, or
 * white ($30) when bit 7 of $05 (the flash's bit 1) is set. */
static void flash_palettes(Mm5Machine *m, uint8_t type, int c)
{
    int y;
    unsigned base = type >= 0x4Fu ? 4u : 0u;
    R(0x05) = (uint8_t)((R(0x05) >> 1) | (c ? 0x80u : 0u));
    for (y = 2; y >= 0; --y) {
        R(0x0601u + base + (unsigned)y) = R(0x0621u + base + (unsigned)y);
        R(0x0605u + base + (unsigned)y) = R(0x0625u + base + (unsigned)y);
        R(0x0609u + base + (unsigned)y) = R(0x0629u + base + (unsigned)y);
        if (R(0x05) & 0x80u) {
            R(0x0601u + base + (unsigned)y) = 0x30u;
            R(0x0605u + base + (unsigned)y) = 0x30u;
            R(0x0609u + base + (unsigned)y) = 0x30u;
        }
    }
    R(0x18) = 0xFFu;
}

/* $FE057: out of the picture: gone, unless one of five types. */
static uint8_t draw_anim(Mm5Machine *m, uint8_t x, uint8_t y);

static uint8_t slot_gone(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t t = O(MM5_O_TYPE, x);
    if (t == 0x4Au || t == 0x4Bu || t == 0x78u || t == 0xABu || t == 0xBAu) { return draw_anim(m, x, y); }
    O(MM5_O_HANDLER, x) = 0u;
    O(MM5_O_TYPE, x) = 0u;
    O(MM5_O_FLASH, x) = 0u;
    O(MM5_O_LIFE, x) = 0u;
    R(0x0438u + x) = 0xFFu;
    return y;
}

/* $FE14E-$FE1FF: frame Y's sprites into OAM from $9F. */
static uint8_t draw_frame(Mm5Machine *m, uint8_t frame, int half)
{
    unsigned p, off;
    uint8_t y, x, bank;
    if (half) {
        R(0x02) = RD(0x8100u + frame);
        R(0x03) = RD(0x8300u + frame);
    } else {
        R(0x02) = RD(0x8000u + frame);
        R(0x03) = RD(0x8200u + frame);
    }
    p = (unsigned)R(0x02) | ((unsigned)R(0x03) << 8);
    /* $FE165: the sprite CHR bank it needs (the top bits of byte 3): 1 any,
     * else $EC,x -- claimed if free ($FF), or it must be the same. */
    bank = (uint8_t)((RD(p + 3u) >> 6) & 3u);
    y = 3u;
    if (bank != 1u) {
        y = 0u;
        if (R(0xECu + bank) & 0x80u) {
            R(0xECu + bank) = RD(p);
        } else if (R(0xECu + bank) != RD(p)) {
            return y;
        }
    }
    y = 1u;
    R(0x04) = RD(p + 1u);
    y = 2u;
    x = RD(p + 2u);
    off = ((unsigned)RD(0x8400u + x) | ((unsigned)RD(0x8500u + x) << 8));
    off = (off - 3u) & 0xFFFFu;
    R(0x05) = (uint8_t)off;
    R(0x06) = (uint8_t)(off >> 8);
    x = R(0x9F);
    if (x == 0u) { spill_parts(m, p, off, y, R(0x04)); return y; }
    for (;;) {
        unsigned s;
        int hide;
        ++y;
        R(0x0201u + x) = RD(p + y);
        R(0x07) = RD(off + y);
        if (R(0x10) & 0x80u) { R(0x07) = (uint8_t)(0xF8u - R(0x07)); }
        s = (unsigned)R(0x12) + R(0x07);
        R(0x0200u + x) = (uint8_t)s;
        hide = (R(0x07) & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
        if (hide) {
            ++y;                                       /* $FE200 */
            R(0x0200u + x) = 0xF8u;
        } else {
            ++y;
            R(0x0202u + x) = (uint8_t)((RD(p + y) ^ R(0x10)) | R(0x11));
            R(0x07) = RD(off + y);
            if (R(0x10) & 0x40u) { R(0x07) = (uint8_t)(0xF8u - R(0x07)); }
            s = (unsigned)R(0x13) + R(0x07);
            R(0x0203u + x) = (uint8_t)s;
            hide = (R(0x07) & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
            if (m->wide_spawn != 0u) {                 /* WIDE SPAWN: the 16-bit X -- a wing object's */
                long px = (long)m->wide_sx + (int8_t)R(0x07);   /* pieces in the window only */
                hide = px < 0L || px > 0xFFL;
            }
            if (hide) {
                R(0x0200u + x) = 0xF8u;               /* $FE201 */
            } else {
                x = (uint8_t)(x + 4u);
                R(0x9F) = x;
                if (x == 0u) {
                    if ((int8_t)(R(0x04) - 1u) >= 0) { spill_parts(m, p, off, y, (uint8_t)(R(0x04) - 1u)); }
                    return y;
                }
            }
        }
        if ((int8_t)--R(0x04) < 0) { return y; }
    }
}

/* $FE08F: the slot's bank ($E33B by type), its animation stepped, its hit
 * flash, then its frame drawn (if on screen). */
static uint8_t draw_anim(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a, t;
    unsigned p;
    y = O(MM5_O_TYPE, x);
    a = RD(0xE33Bu + y);
    if (a != R(0xF5)) { mm5_banks_a(m, a); }
    a = (uint8_t)((O(MM5_O_FLAGS, x) & 0x70u) << 1);
    R(0x10) = (uint8_t)(a & 0xC0u);
    R(0x11) = (uint8_t)(a & 0x20u);
    y = O(MM5_O_ANIM, x);
    if (y == 0u) { return y; }
    R(0x00) = RD(0x8600u + y);
    R(0x01) = RD(0x8700u + y);
    p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
    y = 0u;
    R(0x02) = RD(p);
    R(0x03) = (uint8_t)(R(0x02) & 0x7Fu);
    if (!(O(MM5_O_FLASH, x) & 0x80u) && R(0x5A) == 0u) {
        a = O(MM5_O_TIMER, x);
        ++O(MM5_O_TIMER, x);
        y = 1u;
        if (a == RD(p + 1u)) {
            O(MM5_O_TIMER, x) = 0u;
            a = (uint8_t)(O(MM5_O_FRAME, x) & 0x7Fu);
            ++O(MM5_O_FRAME, x);
            if (a == R(0x03)) { O(MM5_O_FRAME, x) = 0u; }
        }
    }
    a = (uint8_t)(O(MM5_O_FLASH, x) & 0x7Fu);
    O(MM5_O_FLASH, x) = a;
    if (a != 0u) {
        --O(MM5_O_FLASH, x);
        y = t = O(MM5_O_TYPE, x);
        if (t == 0x44u || t == 0x4Fu || t == 0x7Cu || t == 0xA0u || t == 0xA5u || t == 0xAAu) {
            flash_palettes(m, t, (a >> 1) & 1u);
            y = 0xFFu;
        } else {
            int boss = 0;
            if (x == R(0x56)) {
                y = R(0x2F);
                boss = (y & 0x80u) != 0u;
            }
            if (boss) {
                if ((a >> 1) & 1u) { return draw_frame(m, 0x54u, 0); }   /* $FE124: its white frame, on screen or not */
            } else if ((a >> 1) & 1u) {
                return y;                              /* flashing: not drawn this frame */
            }
        }
    }
    y = (uint8_t)((O(MM5_O_FRAME, x) & 0x7Fu) + 2u);
    a = RD(p + y);
    if (a == 0u) { return slot_gone(m, x, y); }
    y = a;
    if (!(O(MM5_O_FLAGS, x) & 0x80u)) { return y; }
    return draw_frame(m, y, (R(0x02) & 0x80u) != 0u);
}

/* $DFC3: one slot: on this screen (its X against the camera), or off it
 * (gone, unless kept: $0528 bit 3 and within $30), above or below (Mega
 * Man fallen: state 7). */
static uint8_t draw_slot(Mm5Machine *m, uint8_t x, uint8_t y)
{
    unsigned d;
    uint8_t c, hi;
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0x7Fu);
    d = (unsigned)O(MM5_O_XLO, x) - R(0xFC);
    R(0x13) = (uint8_t)d;
    c = (uint8_t)(d <= 0xFFu);                        /* the SBC's carry: no borrow */
    hi = (uint8_t)(O(MM5_O_XHI, x) - R(0xF9) - (c ? 0u : 1u));
    c = (uint8_t)((unsigned)O(MM5_O_XHI, x) >= (unsigned)R(0xF9) + (c ? 0u : 1u));
    if (m->wide_spawn != 0u) {                         /* WIDE SPAWN: the 16-bit X against the wide window */
        long rel = ((long)O(MM5_O_XHI, x) * 256L + O(MM5_O_XLO, x)) - ((long)R(0xF9) * 256L + R(0xFC));
        long lo, whi;
        mm5_wide_window(m, &lo, &whi);
        m->wide_sx = (int16_t)(rel < -0x7FFFL ? -0x7FFFL : rel > 0x7FFFL ? 0x7FFFL : rel);
        if (rel >= lo && rel < whi) {
            hi = 0u;                                  /* in the view: as on the screen */
        } else {
            long dd = rel < lo ? lo - rel : rel - whi;   /* past the edge, as the ROM's $30 test */
            if (!(O(MM5_O_FLAGS, x) & 0x08u)) { return slot_gone(m, x, y); }
            if (dd >= 0x30L) { goto below; }
            if (O(MM5_O_YHI, x) == 0u) { return draw_anim(m, x, y); }
            if (!(O(MM5_O_YHI, x) & 0x80u)) { goto below; }
            goto above;
        }
    }
    if (hi != 0u) {
        uint8_t a;
        if (!(O(MM5_O_FLAGS, x) & 0x08u)) { return slot_gone(m, x, y); }
        a = R(0x13);
        if (!c) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
        if (a >= 0x30u) { goto below; }
        a = O(MM5_O_YHI, x);
        if (a == 0u) { return draw_anim(m, x, y); }   /* kept: stepped, not drawn */
        if (!(a & 0x80u)) { goto below; }
        goto above;
    }
    R(0x12) = O(MM5_O_YLO, x);
    {
        uint8_t a = O(MM5_O_YHI, x);
        if (a == 0u) {                                /* $E082: on screen */
            O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x80u);
            if (O(MM5_O_FLAGS, x) & 0x04u) { return y; }
            return draw_anim(m, x, y);
        }
        if (!(a & 0x80u)) { goto below; }
        if (x == 0u && R(0xAF) != 0u) { goto fell; }
    }
above:
    if (R(0x12) >= 0x80u || x == 0u) { return draw_anim(m, x, y); }
below:
    if (x != 0u) { return slot_gone(m, x, y); }
    if (R(0xAF) != 0u) { return y; }
fell:
    if (!(R(0x17) & 0x40u)) {                          /* $E01F: Mega Man fell: state 7 */
        if (R(0x30) == 7u) { return y; }
        R(0x30) = 7u;
        R(0x0468) = 0x2Cu;
        R(0x0480) = 0x01u;
        mm5_music(m, 0xF0u, x);
        mm5_sfx(m, 0x1Du, x);
        return y;
    }
    R(0x03D8) = 0u;                                   /* $E042: (pad 2's B held: back up) */
    R(0x03F0) = R(0xAF) != 0u ? 0xF4u : 0x0Cu;
    return y;
}

uint8_t mm5_draw_objects(Mm5Machine *m, uint8_t y)
{
    mm3_spill_reset(&m->spill);                        /* (host-only) */
    /* A second lag in one pass (the NMI after the one taken before this
     * draw, as $E0C1's in Dark Man 1's fight): the ROM's comes in the draw,
     * $95 up, so no OAM DMA; the port takes it here, not at the wait's
     * ($95 cleared, the new sprites DMA'd a frame early). */
    if (R(0x95) != 0u) { mm5_lag_count(m); }
    R(0xEC) = 0xFFu;
    R(0xEE) = 0xFFu;
    R(0xEF) = 0xFFu;
    if (R(0x74) != 0u) {
        fixed_sprites(m);
        R(0xEE) = 0x28u;
    }
    ++R(0x9D);
    if (!(R(0x9D) & 1u)) {
        y = bars_forward(m, y);
        for (R(0x9E) = 0u; R(0x9E) != 0x18u; ++R(0x9E)) {
            if (O(MM5_O_TYPE, R(0x9E)) != 0u) { y = draw_slot(m, R(0x9E), y); }
        }
    } else {
        uint8_t t = O(MM5_O_TYPE, R(0x56));
        if (t == 0x6Eu) { y = bars_forward(m, y); }
        for (R(0x9E) = 0x17u; !(R(0x9E) & 0x80u); --R(0x9E)) {
            if (O(MM5_O_TYPE, R(0x9E)) != 0u) { y = draw_slot(m, R(0x9E), y); }
        }
        if (t != 0x6Eu) { y = bars_backward(m, y); }
    }
    if (R(0xEF) & 0x80u) { R(0xEF) = (uint8_t)(R(0xEE) + 1u); }
    return y;
}

uint8_t mm5_objects_sprites(Mm5Machine *m, uint8_t y)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    R(0x9F) = 4u;
    mm5_clear_oam(m, 0u);
    y = mm5_draw_objects(m, y);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm5_bankswitch(m);
    return y;
}

uint8_t mm5_objects_frame(Mm5Machine *m, uint8_t y)
{
    ++R(0x95);
    mm5_lag_count(m);                                  /* an NMI in its draw ($95 up: no uploads), Q6 */
    y = mm5_objects_sprites(m, y);
    R(0x95) = 0u;
    mm5_wait(m, 1u);
    return y;
}

uint8_t mm5_objects_frame_c0(Mm5Machine *m, uint8_t y)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    unsigned x;
    ++R(0x95);
    for (x = 0u; x != 0xC0u; x += 4u) { R(0x0200u + x) = 0xF8u; }
    R(0x9F) = 4u;
    y = mm5_draw_objects(m, y);
    R(0x95) = 0u;
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm5_bankswitch(m);
    mm5_wait(m, 1u);
    return y;
}

/* ---- the object engine (bank $1C $8000), as far as Q3 needs --------------------- */

/* $FF2C4: slot X emptied. */
void mm5_slot_delete(Mm5Machine *m, uint8_t x)
{
    static const uint16_t k_zero[] = {
        MM5_O_HANDLER, MM5_O_TYPE, MM5_O_FLASH, MM5_O_LIFE, 0x0408u, MM5_O_VARA, MM5_O_VARB,
        MM5_O_VARC, MM5_O_VARD, MM5_O_VARE, MM5_O_VARF, MM5_O_VARG, MM5_O_SPAWN
    };
    unsigned i;
    R(0x0438u + x) = 0xFFu;
    for (i = 0u; i < sizeof k_zero / sizeof k_zero[0]; ++i) { R(k_zero[i] + x) = 0u; }
}

/* $F06D: the box of slot x ($0408's size: $F0B1 high, $F0F1 wide) less the
 * shot's ($5B: $F131/$F145); $02 = y. */
static void shot_box(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t k;
    R(0x02) = y;
    k = (uint8_t)(R(0x0408u + x) & 0x3Fu);
    R(0x00) = RD(0xF0B1u + k);
    R(0x01) = RD(0xF0F1u + k);
    if (R(0x32) == 1u) {
        k = RD(0xF159u + O(MM5_O_FRAME, y));
        if (k == 0u) { k = R(0x5B); }
    } else if (O(MM5_O_TYPE, y) == 0xC2u) {
        k = 0x13u;
    } else {
        k = R(0x5B);
    }
    R(0x00) = (uint8_t)(R(0x00) - RD(0xF131u + k));
    R(0x01) = (uint8_t)(R(0x01) - RD(0xF145u + k));
}

/* $EFF8: Mega Man's shots (slots 3-1, types $70 up) against slot x: the
 * carry clear and $10 = the shot's slot on a hit. */
int mm5_shot_hits(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x10) = 1u;
    if (O(MM5_O_TYPE, x) == 0u || !(O(MM5_O_FLAGS, x) & 0x80u) || (O(MM5_O_FLAGS, x) & 0x04u) ||
        O(MM5_O_YHI, x) != 0u) {
        return 1;
    }
    for (y = 3u; y != 0u; --y) {
        uint8_t a;
        int c;
        if (O(MM5_O_TYPE, y) == 0u || !(O(MM5_O_FLAGS, y) & 0x80u) || O(MM5_O_YHI, y) != 0u ||
            O(MM5_O_TYPE, y) < 0x70u) {
            continue;
        }
        shot_box(m, x, y);
        a = (uint8_t)(O(MM5_O_XLO, y) - O(MM5_O_XLO, x));
        c = O(MM5_O_XLO, y) >= O(MM5_O_XLO, x);
        R(0x02) = (uint8_t)(O(MM5_O_XHI, y) - O(MM5_O_XHI, x) - (c ? 0u : 1u));
        c = (unsigned)O(MM5_O_XHI, y) >= (unsigned)O(MM5_O_XHI, x) + (c ? 0u : 1u);
        if (!c) {
            a = (uint8_t)((a ^ 0xFFu) + 1u);
            R(0x02) = (uint8_t)((R(0x02) ^ 0xFFu) + (a == 0u ? 1u : 0u));
        }
        if (a >= R(0x01) || R(0x02) != 0u) { continue; }
        a = (uint8_t)(O(MM5_O_YLO, y) - O(MM5_O_YLO, x));
        if (O(MM5_O_YLO, y) < O(MM5_O_YLO, x)) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
        if (a >= R(0x00)) { continue; }
        R(0x10) = y;
        return 0;
    }
    return 1;
}

/* $EF87: slot x touching Mega Man (the box by $0408's size, less 7 high
 * while he slides): the carry clear. */
int mm5_touch(Mm5Machine *m, uint8_t x)
{
    uint8_t k, a;
    int c;
    if (!(O(MM5_O_FLAGS, 0u) & 0x80u) || (O(MM5_O_YHI, 0u) | O(MM5_O_YHI, x)) != 0u ||
        !(O(MM5_O_FLAGS, x) & 0x80u) || (O(MM5_O_FLAGS, x) & 0x04u)) {
        return 1;
    }
    k = (uint8_t)(R(0x0408u + x) & 0x3Fu);
    a = (uint8_t)(O(MM5_O_XLO, 0u) - O(MM5_O_XLO, x));
    c = O(MM5_O_XLO, 0u) >= O(MM5_O_XLO, x);
    R(0x00) = (uint8_t)(O(MM5_O_XHI, 0u) - O(MM5_O_XHI, x) - (c ? 0u : 1u));
    c = (unsigned)O(MM5_O_XHI, 0u) >= (unsigned)O(MM5_O_XHI, x) + (c ? 0u : 1u);
    if (!c) {
        a = (uint8_t)((a ^ 0xFFu) + 1u);
        R(0x00) = (uint8_t)((R(0x00) ^ 0xFFu) + (a == 0u ? 1u : 0u));
    }
    if (a >= RD(0xF0F1u + k) || R(0x00) != 0u) { return 1; }
    R(0x00) = RD(0xF0B1u + k);
    if (O(MM5_O_ANIM, 0u) == 0x14u || R(0x30) == 2u) { R(0x00) = (uint8_t)(R(0x00) - 7u); }
    a = (uint8_t)(O(MM5_O_YLO, 0u) - O(MM5_O_YLO, x));
    if (O(MM5_O_YLO, 0u) < O(MM5_O_YLO, x)) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return a >= R(0x00);
}

/* The 6502 carry of a compare. */
#define CMPC(a, b) (m->carry = (uint8_t)(a) >= (uint8_t)(b))
/* ... and its Z flag (BEQ/BNE after it). */
#define CMPEQ(a, b) (CMPC(a, b), (uint8_t)(a) == (uint8_t)(b))

/* $8244: the Charge Kick's ($32 = 9) energy, 3 less, unless the shot
 * moves. */
static void kick_cost(Mm5Machine *m)
{
    uint8_t y = R(0x10), a;
    if (O(MM5_O_XSPEED, y) != 0u) { return; }
    m->carry = R(0xB9) >= 3u;
    a = (uint8_t)(R(0xB9) - 3u);
    if (!(a & 0x80u)) { a = 0x80u; }
    R(0xB9) = a;
}

/* $8288: a hit the Charge Kick's energy pays for ($BC, 2 less). */
static void kick_hit(Mm5Machine *m, uint8_t x)
{
    uint8_t a = O(MM5_O_FLASH, x), b;
    if (a != 0u) {
        CMPC(a, 8u);
        if (a != 8u) {
            CMPC(a, 0x30u);
            if (a != 0x30u) { return; }
        }
    }
    b = (uint8_t)(R(0xBC) & 0x7Fu);
    m->carry = b >= 2u;
    b = b >= 2u ? (uint8_t)(b - 2u) : 0u;
    R(0xBC) = (uint8_t)(b | 0x80u);
}

/* $81FF: the shot (slot y) gone; the Power Stone's ($72) a spark ($C2). */
static void shot_gone(Mm5Machine *m, uint8_t y)
{
    uint8_t t = O(MM5_O_TYPE, y);
    mm5_slot_delete(m, y);
    if (!CMPEQ(t, 0x72u)) { return; }
    O(MM5_O_TYPE, y) = 0xC2u;
    O(MM5_O_ANIM, y) = 0x42u;
    O(MM5_O_FRAME, y) = 0u;
    O(MM5_O_TIMER, y) = 0u;
}

/* $81E0: the shot's end -- gone, unless it goes through (the Charge
 * ($5B $0E) through a foe of 4 or more, the Gravity Hold and the Star
 * Crash); the Charge Kick ($79) goes on. */
static void shot_after(Mm5Machine *m, uint8_t x)
{
    uint8_t y = R(0x10);
    if (CMPEQ(R(0x32), 7u) || CMPEQ(R(0x32), 8u)) { return; }
    if (CMPEQ(O(MM5_O_TYPE, y), 0x79u)) {
        kick_hit(m, x);
        R(0x0588u + y) = 0xC8u;                       /* $821B */
        O(MM5_O_HANDLER, y) = 0xB6u;
        return;
    }
    if (CMPEQ(R(0x5B), 0x0Eu) && !CMPC(R(0x12), 4u)) { return; }
    shot_gone(m, y);
}

void mm5_shot_hit(Mm5Machine *m, uint8_t x)
{
    uint8_t keep = R(0xF6), y, a;
    R(0xF6) = R(0x32);
    if (!CMPEQ(R(0x32), 0x0Cu)) {
    } else if (!CMPEQ(R(0x10), 1u)) {
        R(0xF6) = 0u;
    }
    mm5_bankswitch(m);
    if (CMPEQ(R(0x32), 1u) || CMPEQ(R(0x32), 9u)) {
        y = O(MM5_O_TYPE, x);
        if (RD(0xA800u + y) & 0x80u) {                 /* $80BF: gone at a touch */
            mm5_slot_delete(m, x);
            if (CMPEQ(R(0x32), 9u)) {
                kick_cost(m);
                mm5_slot_delete(m, R(0x10));
            }
            goto out;
        }
    }
    y = O(MM5_O_TYPE, x);                              /* $80DB */
    if (((RD(0xA800u + y) & 0x7Fu) | R(0x00)) == 0u) { goto out; }
    if (CMPEQ(R(0x32), 9u)) {
        kick_cost(m);
        y = O(MM5_O_TYPE, x);
    }
    if (R(0x00) != 0u) {                               /* $80F3: $0408 bit 6, the shots count */
        if (R(0x32) == 0u) {
            if (RD(0xA800u + y) != 0u) {               /* the buster: 1, or 3 charged */
                a = CMPC(R(0x5B), 0x0Eu) ? 3u : 1u;
                goto damage;
            }
        } else {
            a = (uint8_t)(RD(0xA800u + y) & 0x7Fu);
            if (a != 0u) { goto damage; }
        }
    }
    /* $8113: the shot turned away */
    y = R(0x10);
    if (CMPEQ(R(0x32), 1u)) { shot_gone(m, y); goto out; }
    if (CMPEQ(R(0x32), 7u) || CMPEQ(R(0x32), 8u)) { goto out; }
    if (CMPEQ(R(0x32), 4u)) {
        if (CMPEQ(O(MM5_O_TYPE, y), 0x72u)) { shot_gone(m, y); }
        goto out;
    }
    if (CMPEQ(O(MM5_O_TYPE, y), 0x79u)) {
        R(0x0588u + y) = 0xC8u;
        O(MM5_O_HANDLER, y) = 0xB6u;
        goto out;
    }
    mm5_sfx(m, 0x1Eu, x);
    mm5_slot_delete(m, y);
    O(MM5_O_TYPE, y) = 0x46u;
    O(MM5_O_DIR, y) = (uint8_t)((O(MM5_O_DIR, y) ^ 3u) | 8u);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_YSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 4u;
    O(MM5_O_YSPEED, y) = 4u;
    if (CMPEQ(O(MM5_O_ANIM, y), 0xA9u)) {
        O(MM5_O_ANIM, y) = 0xA8u;
        O(MM5_O_FRAME, y) = 0u;
        O(MM5_O_TIMER, y) = 0u;
    }
    goto out;
damage:                                                /* $8176 */
    R(0x11) = (uint8_t)(a & 0x7Fu);
    a = O(MM5_O_FLASH, x);
    if (a & 0x80u) { a = (uint8_t)(a & 0x7Fu); }
    if (a == 0u) {
        O(MM5_O_FLASH, x) = 8u;
        if (CMPEQ(x, R(0x56)) && (R(0x2F) & 0x80u)) {
            O(MM5_O_FLASH, x) = (uint8_t)((O(MM5_O_FLASH, x) & 0x80u) | 0x30u);
        }
        mm5_sfx(m, 0x2Au, x);
        R(0x12) = O(MM5_O_LIFE, x);
        m->carry = R(0x12) >= R(0x11);
        a = (uint8_t)(R(0x12) - R(0x11));
        O(MM5_O_LIFE, x) = a;
        if (a == 0u || !m->carry) {                    /* $81B3: dead */
            uint8_t nt;
            O(MM5_O_LIFE, x) = 0u;
            nt = RD(0x87C3u + y);
            if (nt != 0u) {                            /* $822C: made another type */
                uint8_t life = O(MM5_O_LIFE, x);
                mm5_slot_delete(m, x);
                O(MM5_O_LIFE, x) = life;
                O(MM5_O_TYPE, x) = nt;
                R(0x0408u + x) = 0u;
            } else if (CMPEQ(R(0x32), 7u)) {   /* $8257: the Gravity Hold's */
                uint8_t k438, t;
                unsigned v;
                t = O(MM5_O_TYPE, x);
                k438 = R(0x0438u + x);
                mm5_slot_delete(m, x);
                R(0x0438u + x) = k438;
                O(MM5_O_VARA, x) = 0x14u;
                O(MM5_O_YSPEED, x) = 0u;               /* ($EA1E,x: a ROM address, no write) */
                R(0x0408u + x) = 0u;
                v = (uint8_t)(RD(0xE33Bu + t) - 0x12u);
                v = (v >> 1) + 0xC6u;
                m->carry = v > 0xFFu;
                O(MM5_O_TYPE, x) = (uint8_t)v;
                goto out;
            } else {                                   /* $81C6: the explosion */
                mm5_slot_delete(m, x);
                mm5_sfx(m, 0x2Bu, x);
                O(MM5_O_TYPE, x) = 0xB8u;
                mm5_anim_set(m, x, 0x42u);
                mm5_speed_y_reset(m, x);
                O(MM5_O_FLAGS, x) = 0u;
            }
        }
    }
    shot_after(m, x);
out:                                                   /* $8225 */
    R(0xF6) = keep;
    mm5_bankswitch(m);
}

/* $8332: Mega Man dies: the music stopped, the sound, his energy $80, state
 * 7 (the timer $012C), sixteen pieces (type 3, animation $19) from the
 * free slots 23 down to 5.  x: the X it is called with ($A6 after). */
void mm5_player_die(Mm5Machine *m, uint8_t x)
{
    mm5_music(m, 0xF0u, x);
    mm5_sfx(m, 0x1Du, x);
    R(0xB0) = 0x80u;
    R(0x54) = 0u;
    mm5_buster_palette(m);
    O(MM5_O_FLAGS, 0u) = (uint8_t)((O(MM5_O_FLAGS, 0u) & 0xDFu) | 0x04u);
    R(0x30) = 7u;
    O(MM5_O_VARA, 0u) = 0x2Cu;
    O(MM5_O_VARB, 0u) = 1u;
    R(0x11) = 0x0Fu;
    for (;;) {
        uint8_t y, k;
        for (y = 0x17u; y != 4u; --y) {
            if (O(MM5_O_TYPE, y) == 0u) { break; }
        }
        if (y == 4u) { return; }
        mm5_spawn_at(m, 0u, y, 0x19u);
        O(MM5_O_FLAGS, y) = 0x80u;
        O(MM5_O_TYPE, y) = 3u;
        R(0x0408u + y) = 0u;
        O(MM5_O_VARA, y) = 0u;
        O(MM5_O_VARB, y) = 0u;
        k = R(0x11);
        O(MM5_O_XSFRAC, y) = RD(0x83BCu + k);
        O(MM5_O_XSPEED, y) = RD(0x83CCu + k);
        if (O(MM5_O_XSPEED, y) & 0x80u) { O(MM5_O_VARA, y) = 0xFFu; }
        O(MM5_O_YSFRAC, y) = RD(0x83DCu + k);
        O(MM5_O_YSPEED, y) = RD(0x83ECu + k);
        if (O(MM5_O_YSPEED, y) & 0x80u) { O(MM5_O_VARB, y) = 0xFFu; }
        if ((int8_t)--R(0x11) < 0) { return; }
    }
}

/* $82E1: hurt -- state 6 (the way he was: $0498, the knock's probe
 * $04B0), the sweat (slot 5), the sound. */
static void hurt(Mm5Machine *m)
{
    uint8_t a = 4u, y = R(0x30);
    if (y != 2u) {
        a = 0u;
        if (y != 4u) { y = 0u; }
    }
    O(MM5_O_VARC, 0u) = y;
    O(MM5_O_VARD, 0u) = a;
    R(0x54) = 0u;
    R(0x33) = 0u;
    R(0x34) = 0u;
    R(0x38) = 0u;
    R(0x30) = 6u;
    mm5_anim_set(m, 0u, y == 4u ? 0x21u : 0x11u);
    mm5_speed_y_reset(m, 0u);
    mm5_buster_palette(m);
    if (R(0x0305) == 0u) {
        mm5_spawn_at(m, 0u, 5u, 0x12u);
        R(0x040D) = 0u;
        R(0x0305) = 1u;
    }
    mm5_sfx(m, 0x1Cu, R(0xA6));
}

/* $82A5: on a hurting tile ($36, from the scans): $F0 kills; else one off
 * his energy -- hurt, or dead at none. */
static void tile_hurt(Mm5Machine *m, uint8_t x)
{
    if (R(0x17) & 0x40u) { return; }
    if (R(0x36) == 0xF0u) { mm5_player_die(m, x); return; }
    --R(0xB0);
    if (!(R(0xB0) & 0x80u)) { mm5_player_die(m, x); return; }
    hurt(m);
}

/* $83FC: Mega Man on the Super Arrow? ($0558 = $B0): the weapon's table
 * bit 7 for slot x's type (the Z flag: 1 when clear).  Returns Z. */
static int arrow_safe(Mm5Machine *m, uint8_t x)
{
    uint8_t keep;
    if (O(MM5_O_ANIM, 0u) != 0xB0u) { return 0; }
    keep = R(0xF6);
    R(0xF6) = R(0x32);
    mm5_bankswitch(m);
    R(0x10) = RD(0xA800u + O(MM5_O_TYPE, x));
    R(0xF6) = keep;
    mm5_bankswitch(m);
    return !(R(0x10) & 0x80u);
}

/* $82C3: slot x touches Mega Man: its damage ($85C3 by type) off his
 * energy -- hurt, or dead. */
void mm5_touch_hurt(Mm5Machine *m, uint8_t x)
{
    uint8_t a, d;
    if (O(MM5_O_FLASH, 0u) != 0u || R(0x30) >= 6u) { return; }   /* (its own test too: $1DAF.. callers) */
    if (arrow_safe(m, x)) { return; }
    if (R(0x17) & 0x40u) { return; }
    a = (uint8_t)(R(0xB0) & 0x1Fu);
    d = RD(0x85C3u + O(MM5_O_TYPE, x));
    if (a <= d) { mm5_player_die(m, x); return; }
    R(0xB0) = (uint8_t)((a - d) | 0x80u);
    hurt(m);
}

/* $1DAF66 (type $70): a buster shot, straight on; on the screen in a
 * stage whose blocks break ($B0E1), a block ($30) under it broken. */
static void routine_shot(Mm5Machine *m, uint8_t x)
{
    uint8_t d, hi;
    mm5_move_dir_x(m, x);
    d = (uint8_t)(O(MM5_O_XLO, x) - R(0xFC));
    R(0x00) = d;
    hi = (uint8_t)(O(MM5_O_XHI, x) - R(0xF9) - (O(MM5_O_XLO, x) < R(0xFC) ? 1u : 0u));
    if (hi != 0u || d < 0x18u || d >= 0xF4u) { return; }
    if (RD(0xB0E1u + R(0x26)) == 0u) { return; }
    if (R(0x26) == 0x0Bu && (R(0xFA) & 0x0Fu) != 0u) { return; }
    if (R(0x1C) != 0u) { return; }
    (void)mm5_tiles_vertical(m, x, 6u);
    if (R(0x10) != 0x30u) { return; }
    mm5_sfx(m, 0x2Bu, x);                              /* $1DAFA2: a block broken */
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, 0x42u);
    O(MM5_O_TYPE, x) = 1u;
    O(MM5_O_XLO, x) = (uint8_t)((O(MM5_O_XLO, x) & 0xF0u) | 8u);
    O(MM5_O_YLO, x) = (uint8_t)((O(MM5_O_YLO, x) & 0xF0u) | 8u);
    hi = RD(0xB0E1u + R(0x26));
    R(0x00) = RD(0xB0F0u + hi);
    R(0x01) = RD(0xB0F3u + hi);
    if (hi == 2u) {                                    /* $1DB020: Wily 1's, the block cleared */
        uint8_t keep = O(MM5_O_YLO, x);
        O(MM5_O_YLO, x) = R(0x11);
        mm5_block_pos(m, x);
        mm5_block_mark(m, x);
        mm5_block_draw(m, x, 0u, 1);
        O(MM5_O_YLO, x) = keep;
        return;
    }
    if (hi == 3u) {                                    /* $1DB039: castle stage 4's, marked in $05DC */
        uint8_t ky = O(MM5_O_YLO, x), kh = O(MM5_O_XHI, x), y, k;
        O(MM5_O_YLO, x) = R(0x11);
        O(MM5_O_XHI, x) = R(0x13);
        y = R(0x13);
        R(0x00) = (uint8_t)((R(0x11) & 0xF0u) | R(0x13));
        R(0x01) = RD(0xBA18u + y);
        y = RD(0xB9BBu + y);
        while (!(RD(0xB9BEu + y) == R(0x00) && RD(0xB9BFu + y) == O(MM5_O_XLO, x))) {
            y = (uint8_t)(y + 3u);
            if (++R(0x01) == 0u) { break; }
        }
        k = R(0x01);
        R(0x00) = RD(0xF2B2u + (k & 7u));
        R(0x05DCu + (k >> 3)) = (uint8_t)(R(0x05DCu + (k >> 3)) | R(0x00));
        mm5_block_pos(m, x);
        mm5_block_mark(m, x);
        mm5_block_draw(m, x, RD(0xBA1Bu + k), 1);
        O(MM5_O_XHI, x) = kh;
        O(MM5_O_YLO, x) = ky;
        R(0x95) = 0u;
        mm5_wait(m, 1u);
        ++R(0x95);
        return;
    }
    if (hi != 1u) { mm5_fault(m, 0x1D0000u | (uint32_t)(R(0x00) | (R(0x01) << 8))); return; }
    {                                                  /* $1DAFDC: Stone Man's (the list at $B0AD) */
        int y;
        for (y = 0x30; y >= 0; y -= 4) {
            uint8_t k, a;
            if (RD(0xB0ADu + (unsigned)y) != O(MM5_O_XHI, x)) { continue; }
            if (RD(0xB0AEu + (unsigned)y) != R(0x22)) { continue; }
            a = RD(0xB0AFu + (unsigned)y);
            if (a != R(0x03)) { continue; }
            R(0x10) = a;
            k = R(0x43);
            R(0x06C2u + k) = a;
            R(0x06C0u + k) = RD(0xB0ADu + (unsigned)y);
            R(0x06C1u + k) = RD(0xB0AEu + (unsigned)y);
            a = RD(0xB0B0u + (unsigned)y);
            R(0x06C3u + k) = a;
            R(0x43) = (uint8_t)(k + 4u);
            mm5_block_draw(m, x, a, 1);
            return;
        }
    }
}

/* $1DB833 (type 3): a piece of Mega Man, flying straight (var_a/var_b the
 * speeds' high bytes); gone off the screen. */
static void routine_piece(Mm5Machine *m, uint8_t x)
{
    unsigned s;
    if (!(O(MM5_O_FLAGS, x) & 0x80u)) { mm5_slot_delete(m, x); return; }
    s = (unsigned)O(MM5_O_XFRAC, x) + O(MM5_O_XSFRAC, x);
    O(MM5_O_XFRAC, x) = (uint8_t)s;
    s = (unsigned)O(MM5_O_XLO, x) + O(MM5_O_XSPEED, x) + (s >> 8);
    O(MM5_O_XLO, x) = (uint8_t)s;
    O(MM5_O_XHI, x) = (uint8_t)(O(MM5_O_XHI, x) + O(MM5_O_VARA, x) + (s >> 8));
    s = (unsigned)O(MM5_O_YFRAC, x) + O(MM5_O_YSFRAC, x);
    O(MM5_O_YFRAC, x) = (uint8_t)s;
    s = (unsigned)O(MM5_O_YLO, x) + O(MM5_O_YSPEED, x) + (s >> 8);
    O(MM5_O_YLO, x) = (uint8_t)s;
    O(MM5_O_YHI, x) = (uint8_t)(O(MM5_O_YHI, x) + O(MM5_O_VARB, x) + (s >> 8));
    if (O(MM5_O_YHI, x) != 0u) { mm5_slot_delete(m, x); }
}

/* Bank $1C $8000: every slot's routine by its handler ($0588/$05A0, the
 * type's first from $88C3/$8993; its bank at $A000 from $86C3; the carry
 * the dispatch's CMP $F6 leaves), then from slot 5 on the shots against it
 * ($805B), and a touch hurting Mega Man ($8082); last the hurting tiles. */
void mm5_objects_run(Mm5Machine *m)
{
    uint8_t x;
    R(0xA6) = 1u;
    for (x = 1u; x != 0x18u; x = ++R(0xA6)) {
        uint8_t t = O(MM5_O_TYPE, x), bank;
        uint16_t h;
        if (t == 0u) { continue; }
        if (!(O(MM5_O_HANDLER, x) & 0x80u)) {
            R(0x0588u + x) = RD(0x88C3u + t);
            O(MM5_O_HANDLER, x) = RD(0x8993u + t);
        }
        bank = RD(0x86C3u + t);
        m->carry = 1;
        if (bank != R(0xF6)) {
            m->carry = bank >= R(0xF6);
            R(0xF6) = bank;
            mm5_bankswitch(m);
        }
        R(0x00) = R(0x0588u + x);
        R(0x01) = O(MM5_O_HANDLER, x);
        h = (uint16_t)(R(0x00) | (R(0x01) << 8));
        if (h == 0x8A63u || h == 0x8A64u) {            /* an RTS */
        } else if (h == 0xAF66u && bank == 0x1Du) {
            routine_shot(m, x);
        } else if (h == 0xB833u && bank == 0x1Du) {
            routine_piece(m, x);
        } else if (mm5_enemy_routine(m, x, bank, h) < 0) {
            return;
        }
        if (m->faults) { return; }
        x = R(0xA6);                                   /* (the routines keep X) */
        if (m->ga.on) { mm5_ga_kill(m, x); }           /* $805B: the gauntlet's kill (mm5_game.c) */
        if (x >= 5u) {                                 /* $805B */
            int c;
            if (R(0x30) < 6u && O(MM5_O_ANIM, 0u) == 0xB0u) {
                c = mm5_touch(m, x);
            } else {
                c = mm5_shot_hits(m, x);
            }
            if (!c) {
                R(0x00) = (uint8_t)(R(0x0408u + x) & 0x40u);
                mm5_shot_hit(m, x);
                if (m->faults) { return; }
            }
        }
        if ((R(0x0408u + x) & 0x80u) && O(MM5_O_FLASH, 0u) == 0u && R(0x30) < 6u) {   /* $8082 */
            if (!mm5_touch(m, x)) {
                mm5_touch_hurt(m, x);
                if (m->faults) { return; }
            }
        }
    }
    if (R(0x36) != 0u && O(MM5_O_FLASH, 0u) == 0u && R(0x30) < 6u) { tile_hurt(m, 0x18u); }
    R(0x36) = 0u;
}
