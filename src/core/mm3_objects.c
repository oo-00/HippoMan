/* mm3_objects.c -- Mega Man 3's object engine.  See mm3_objects.h. */
#include "core/mm3_objects.h"
#include "core/mm3_game.h"

#include "core/mm3_enemies.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

/* The slot arrays ($20 apart). */
#define O_FLAGS   0x0300u
#define O_XSUB    0x0340u
#define O_X       0x0360u
#define O_XSCR    0x0380u
#define O_YSUB    0x03A0u
#define O_Y       0x03C0u
#define O_YSCR    0x03E0u
#define O_VYSUB   0x0440u
#define O_VY      0x0460u
#define O_SPAWN   0x04C0u
#define O_HP      0x04E0u
#define O_SPRITE  0x0580u
#define O_FRAME   0x05A0u
#define O_ANIM    0x05C0u
#define O_TIMER   0x05E0u

#define ZOAM      0x97u          /* the next free OAM entry */
#define ZFRAME95  0x95u          /* frame counter */

#define T_BIKKY_OAM   0xC6D8u    /* LC5E9's fixed sprite groups */
#define T_WILY_OAM    0xC708u
#define T_BAR_TILES   0xF313u    /* LF2BB: an HP bar's tiles */
#define T_BAR_ATTR    0xF318u
#define T_BAR_X       0xF31Bu

void mm3_objects_clear_oam(Mm3Machine *m)
{
    uint8_t x;
    if (R(0x30u) == 0x07u) {
        x = 0x6Cu;
        R(ZOAM) = x;
    } else {
        x = R(ZOAM);
        if (x == 0x04u) { R(0x0200u) = 0xF8u; }
        if (R(zirq_scanline_flag) == 0u && R(0x72u) != 0u) { x = 0x30u; }
    }
    do { R(0x0200u + x) = 0xF8u; x = (uint8_t)(x + 4u); } while (x != 0u);
    if (R(zirq_scanline_flag) != 0u) { return; }
    if (R(0x71u) != 0u) {
        int y;
        R(0x71u) = 0u;
        for (y = 0x2C; y >= 0; y -= 4) {
            R(0x0200u + (unsigned)y) = RD(T_BIKKY_OAM + (unsigned)y);
            R(0x0201u + (unsigned)y) = RD(T_BIKKY_OAM + 1u + (unsigned)y);
            R(0x0202u + (unsigned)y) = RD(T_BIKKY_OAM + 2u + (unsigned)y);
            R(0x0203u + (unsigned)y) = RD(T_BIKKY_OAM + 3u + (unsigned)y);
        }
        R(0x72u) = 0xFCu;
        R(ZOAM) = 0x30u;
        return;
    }
    if (R(0x72u) != 0u) {
        int y;
        for (y = 0x14; y >= 0; y -= 4) { --R(0x0203u + (unsigned)y); }
        if ((R(ZFRAME95) & 1u) == 0u) {
            for (y = 0x14; y >= 0; y -= 4) { --R(0x021Bu + (unsigned)y); }
        }
        R(ZOAM) = 0x30u;
        return;
    }
    if (R(zirq_index_undo) == 0x02u) {
        uint8_t y;
        int xx;
        unsigned sh = ((unsigned)(R(0xF9u) & 3u) << 8 | R(zscreen_xcoord_undo)) >> 2;
        R(z00) = (uint8_t)sh;
        y = (uint8_t)((R(ZFRAME95) & 1u) << 5);
        for (xx = 0x1C; xx >= 0; xx -= 4) {
            R(0x0200u + (unsigned)xx) = RD(T_WILY_OAM + y);
            R(0x0201u + (unsigned)xx) = RD(T_WILY_OAM + 1u + y);
            R(0x0202u + (unsigned)xx) = RD(T_WILY_OAM + 2u + y);
            R(0x0203u + (unsigned)xx) = (uint8_t)(RD(T_WILY_OAM + 3u + y) - R(z00));
            y = (uint8_t)(y + 4u);
        }
        R(ZOAM) = 0x20u;
    }
}

void mm3_objects_clear(Mm3Machine *m)
{
    unsigned x;
    for (x = 0x1Fu; x != 0u; --x) {
        R(O_FLAGS + x) = 0u;
        R(O_SPAWN + x) = 0xFFu;
    }
    R(0x71u) = 0u;
    R(0x72u) = 0u;
}

/* ---- WIDE SPAWN (mm3_machine.h; docs/WIDESCREEN_PLAN.md §5) --------------------- */

void mm3_wide_window(const Mm3Machine *m, long *lo, long *hi)
{
    const uint8_t *ram = m->ram;
    long     w = m->wide_spawn, cam, first, last;
    *lo = 0L;
    *hi = 256L;
    if (w == 0L) { return; }
    if (!(ram[0x2Au] & 0x20u) || m->vscroll) { return; }   /* a vertical room, or sliding to one */
    cam   = (long)ram[0xF9u] * 256L + ram[zscreen_xcoord_undo];
    first = (long)(uint8_t)(ram[0xF9u] - ram[0x2Du]);   /* the room's screens (mm3_wide.c's bg) */
    last  = first + ram[0x2Cu];
    first = first * 256L - cam;                       /* its ends, on the screen */
    last  = (last + 1L) * 256L - cam;
    *lo = -w > first ? -w : first;
    *hi = 256L + w < last ? 256L + w : last;
    if (*lo > 0L) { *lo = 0L; }                       /* never narrower than the ROM's */
    if (*hi < 256L) { *hi = 256L; }
}

uint8_t mm3_wide_dist(const Mm3Machine *m, uint8_t stock, long d16)
{
    if (m->wide_spawn == 0u) { return stock; }
    if (d16 < 0L) { d16 = -d16; }
    return d16 > 0xFFL ? 0xFFu : (uint8_t)d16;
}

/* ---- the "no flicker" spill (mm3_video.h) ------------------------------------
 * With mm3_video_nolimit on, the sprites the ROM's emit drops at a full OAM
 * ($97 wrapped to 0) go to m->spill instead: the same emit over locals, so
 * nothing in RAM moves (the ROM's own temporaries keep what they held). */

/* LF2BB's bar from line y_line down to $18 (the ROM's loop ends past $18). */
static void spill_bar(Mm3Machine *m, uint8_t y_line, uint8_t left, uint8_t attr, uint8_t xpos)
{
    if (!mm3_video_nolimit) { return; }
    for (;;) {
        uint8_t y = 4u;
        if (left >= 4u) { left = (uint8_t)(left - 4u); }
        else            { y = left; left = 0u; }
        mm3_spill_add(&m->spill, &m->ram[0x200], y_line, RD(T_BAR_TILES + y), attr, xpos);
        if (y_line == 0x18u) { break; }
        y_line = (uint8_t)(y_line - 8u);
    }
}

/* LF06B's emit loop from part index y with c ($04) parts to go after this
 * one; $10/$11/$12/$13 as the ROM's loop reads them. */
static void spill_parts(Mm3Machine *m, unsigned p2, unsigned p5, uint8_t y, uint8_t c)
{
    if (!mm3_video_nolimit) { return; }
    for (;;) {
        unsigned s;
        uint8_t off, yy, tile, attr, z0 = 0xF0u;
        int hide;
        if (R(0x22u) == 0x08u && (R(0xF9u) == 0x15u || R(0xF9u) == 0x1Au)) { z0 = 0xB0u; }
        ++y;
        tile = RD(p2 + y);
        off = RD(p5 + y);
        s = (unsigned)R(0x12u) + off;
        yy = (uint8_t)s;
        hide = (off & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
        if (!hide && yy >= z0) { hide = 1; }
        ++y;
        if (!hide) {
            attr = (uint8_t)((RD(p2 + y) ^ R(0x10u)) | R(0x11u));
            off = RD(p5 + y);
            s = (unsigned)R(0x13u) + off;
            hide = (off & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
            if (m->wide_spawn != 0u) {                 /* WIDE SPAWN: the 16-bit X, the window's pieces */
                long px = (long)m->wide_sx + (int8_t)off;
                hide = px < 0L || px > 0xFFL;
            }
            if (!hide) { mm3_spill_add(&m->spill, &m->ram[0x200], yy, tile, attr, (uint8_t)s); }
        }
        if ((int8_t)--c < 0) { return; }
    }
}

/* LF2BB: HP bar x (0-2) of the three the HUD shows, if it is on ($B1+x). */
static void hp_bar(Mm3Machine *m, uint8_t x)
{
    uint8_t a = R(0xB1u + x), o;
    if (!(a & 0x80u)) { return; }
    R(z00) = (uint8_t)(R(0xA2u + (a & 0x7Fu)) & 0x7Fu);
    R(z01) = RD(T_BAR_ATTR + x);
    R(z02) = RD(T_BAR_X + x);
    o = R(ZOAM);
    if (o != 0u) {
        R(0x03u) = 0x48u;
        do {
            uint8_t y = 4u, v;
            R(0x0202u + o) = R(z01);
            R(0x0203u + o) = R(z02);
            R(0x0200u + o) = R(0x03u);
            if (R(z00) >= 4u) { v = (uint8_t)(R(z00) - 4u); }
            else              { y = R(z00); v = 0u; }
            R(z00) = v;
            R(0x0201u + o) = RD(T_BAR_TILES + y);
            o = (uint8_t)(o + 4u);
            if (o == 0u) {
                if (R(0x03u) != 0x18u) { spill_bar(m, (uint8_t)(R(0x03u) - 8u), R(z00), R(z01), R(z02)); }
                break;
            }
            R(0x03u) = (uint8_t)(R(0x03u) - 8u);
        } while (R(0x03u) != 0x10u);
    } else {
        spill_bar(m, 0x48u, R(z00), R(z01), R(z02));
    }
    R(ZOAM) = o;
}

static void hp_bars(Mm3Machine *m)
{
    int x;
    if (R(ZFRAME95) & 1u) {
        for (x = 2; x >= 0; --x) { R(0x10u) = (uint8_t)x; hp_bar(m, (uint8_t)x); }
        R(0x10u) = 0xFFu;                             /* the loop's DEC past 0 */
    } else {
        for (x = 0; x < 3; ++x) { R(0x10u) = (uint8_t)x; hp_bar(m, (uint8_t)x); }
        R(0x10u) = 3u;
    }
}

/* LF06B: slot x's current animation frame into OAM. */
static void draw_slot(Mm3Machine *m, uint8_t x)
{
    uint8_t y, a;
    unsigned p0, p2, p5;

    m->wide_sx = R(O_X + x);                          /* (WIDE SPAWN: the emit's 16-bit X) */
    if (R(O_SPRITE + x) & 0x10u) {                    /* positioned in the level */
        unsigned d = (unsigned)R(O_X + x) - R(zscreen_xcoord_undo);
        int carry = d <= 0xFFu;                       /* SBC: no borrow */
        R(0x13u) = (uint8_t)d;
        if (m->wide_spawn != 0u) {                     /* WIDE SPAWN: the 16-bit X against the wide window */
            long rel = ((long)R(O_XSCR + x) * 256L + R(O_X + x)) -
                       ((long)R(0xF9u) * 256L + R(zscreen_xcoord_undo));
            m->wide_sx = (int16_t)(rel < -0x7FFFL ? -0x7FFFL : rel > 0x7FFFL ? 0x7FFFL : rel);
            if (x != 0u) {                            /* (Mega Man: as the ROM -- he is in the 256) */
                long lo, whi;
                mm3_wide_window(m, &lo, &whi);
                if (rel >= lo && rel < whi) {         /* in the view: as on the screen */
                    if (R(O_YSCR + x) == 0u) { goto on_screen_y; }
                    if (R(O_YSCR + x) & 0x80u) { goto clip; }
                    goto despawn;
                }
                if ((R(O_SPRITE + x) & 0x08u) && (rel < lo ? lo - rel : rel - whi) < 0x48L) { goto clip; }
                goto despawn;                         /* past the edge, as the ROM's $48 test */
            }
        }
        d = (unsigned)R(O_XSCR + x) - R(0xF9u) - (carry ? 0u : 1u);
        carry = d <= 0xFFu;
        if ((uint8_t)d == 0u) {
            if (R(O_YSCR + x) == 0u) { goto on_screen_y; }
            if (x == 0u || (R(O_YSCR + x) & 0x80u)) { goto clip; }
            goto despawn;
        }
        if (R(O_SPRITE + x) & 0x08u) {
            a = R(0x13u);
            if (!carry) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
            if (a < 0x48u) { goto clip; }
        }
despawn:
        R(O_FLAGS + x) = 0u;
        R(O_SPAWN + x) = 0xFFu;
        return;
clip:
        R(O_SPRITE + x) &= 0x7Fu;
        if (x == 0u) {                                /* Mega Man off the screen */
            if (!(R(zjoy2_pressed) & 0x01u)) {
                if (!(R(O_YSCR) & 0x80u) && R(0x30u) != 0x0Eu) {
                    R(0x30u) = 0x0Eu;
                    mm3_sfx_queue(m, 0xF2u, 0u);
                    mm3_sfx_queue(m, 0x17u, 0u);
                    return;
                }
                if (!(R(O_YSCR) & 0x80u)) { return; }
            } else if (R(O_YSCR) == 0x01u) {
                R(0x30u) = 0x01u;
                R(O_VYSUB) = 0x10u;
                R(O_VY) = 0x0Du;
            }
        }
        goto draw;
    }
    R(0x13u) = R(O_X + x);
on_screen_y:
    R(0x12u) = R(O_Y + x);
    R(O_SPRITE + x) |= 0x80u;
    if (R(O_SPRITE + x) & 0x04u) { return; }
draw:
    y = 0u;
    R(0x10u) = (uint8_t)(R(O_SPRITE + x) & 0x40u);
    if (R(0x10u) != 0u) { y = 1u; }
    R(0x11u) = y;
    if (x >= 0x10u && R(0x5Au) != 0u) {
        y = 0x15u;
    } else {
        y = 0x1Au;
        if (R(O_ANIM + x) & 0x80u) { y = 0x1Bu; }
    }
    if (y != R(zbank_data_1_undo)) {
        R(zbank_data_1_undo) = y;
        R(z00) = x;
        mm3_bankswitch(m);
    }
    if (R(O_ANIM + x) == 0u) { return; }
    y = (uint8_t)(R(O_ANIM + x) & 0x7Fu);
    R(z00) = RD(0x8000u + y);
    R(z01) = RD(0x8080u + y);
    p0 = (unsigned)R(z00) | ((unsigned)R(z01) << 8);
    if (!((R(zjoy2_pressed) & 0x08u) && ((R(ZFRAME95) & 7u) != 0u || (R(zjoy2_pressed) & 0x80u))) &&
        R(0x58u) == 0u) {
        a = (uint8_t)(R(O_TIMER + x) & 0x7Fu);
        ++R(O_TIMER + x);
        if (a == RD(p0 + 1u)) {
            R(O_TIMER + x) &= 0x80u;
            a = (uint8_t)(R(O_FRAME + x) & 0x7Fu);
            ++R(O_FRAME + x);
            if (a == RD(p0)) { R(O_FRAME + x) = 0u; }
        }
    }
    if (!(R(O_SPRITE + x) & 0x80u)) { return; }
    if ((R(O_TIMER + x) & 0x80u) && (R(znmi_frame) & 0x04u)) { return; }
    a = 0u;
    if (x >= 0x10u && (R(O_HP + x) & 0xE0u) != 0u) {  /* hit flash */
        if (!(R(O_FLAGS + x) & 0x40u) || (R(0x4Fu) & 3u) == 0u) {
            R(O_HP + x) = (uint8_t)(R(O_HP + x) - 0x20u);
        }
        if (R(O_FLAGS + x) & 0x40u) {
            if (!(R(O_HP + x) & 0x20u)) { goto frame_shape; }
            a = 0xAFu;
            goto shape;
        }
        return;
    }
frame_shape:
    a = RD(p0 + (uint8_t)((R(O_FRAME + x) & 0x7Fu) + 2u));
    if (a == 0u) {
        R(O_FLAGS + x) = 0u;
        R(O_SPAWN + x) = 0xFFu;
        return;
    }
shape:
    R(0x02u) = RD(0x8100u + a);
    R(0x03u) = RD(0x8200u + a);
    p2 = (unsigned)R(0x02u) | ((unsigned)R(0x03u) << 8);
    a = RD(p2);
    y = 0x19u;
    if (a & 0x80u) { a &= 0x7Fu; y = 0x14u; }
    R(0x04u) = a;
    if (y != R(zbank_data_2_undo)) {
        R(zbank_data_2_undo) = y;
        R(0x05u) = x;
        mm3_bankswitch(m);
    }
    y = 1u;
    {
        uint8_t idx = (uint8_t)(RD(p2 + 1u) + R(0x11u));
        unsigned lo;
        R(0x11u) = (uint8_t)(R(O_SPRITE + x) & 0x20u);
        lo = (unsigned)RD(0xBE00u + idx) - 2u;
        R(0x05u) = (uint8_t)lo;
        R(0x06u) = (uint8_t)(RD(0xBF00u + idx) - ((lo >> 8) & 1u));
    }
    p5 = (unsigned)R(0x05u) | ((unsigned)R(0x06u) << 8);
    x = R(ZOAM);
    if (x == 0u) { spill_parts(m, p2, p5, y, R(0x04u)); return; }
    for (;;) {
        unsigned s;
        uint8_t off;
        int hide;
        R(z00) = 0xF0u;
        if (R(0x22u) == 0x08u && (R(0xF9u) == 0x15u || R(0xF9u) == 0x1Au)) { R(z00) = 0xB0u; }
        ++y;
        R(0x0201u + x) = RD(p2 + y);
        off = RD(p5 + y);
        s = (unsigned)R(0x12u) + off;
        R(0x0200u + x) = (uint8_t)s;
        hide = (off & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
        if (!hide && R(0x0200u + x) >= R(z00)) { hide = 1; }
        if (hide) {
            ++y;                                      /* @F290: skip the attribute */
        } else {
            ++y;
            R(0x0202u + x) = (uint8_t)((RD(p2 + y) ^ R(0x10u)) | R(0x11u));
            off = RD(p5 + y);
            s = (unsigned)R(0x13u) + off;
            R(0x0203u + x) = (uint8_t)s;
            hide = (off & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
            if (m->wide_spawn != 0u) {                 /* WIDE SPAWN: the 16-bit X -- a wing object's */
                long px = (long)m->wide_sx + (int8_t)off;   /* pieces in the window only */
                hide = px < 0L || px > 0xFFL;
            }
            if (!hide) {
                x = (uint8_t)(x + 4u);
                R(ZOAM) = x;
                if (x == 0u) {
                    if ((int8_t)(R(0x04u) - 1u) >= 0) { spill_parts(m, p2, p5, y, (uint8_t)(R(0x04u) - 1u)); }
                    return;
                }
            }
        }
        if (hide) { R(0x0200u + x) = 0xF8u; }
        if ((int8_t)--R(0x04u) < 0) { return; }
    }
}

void mm3_objects_draw(Mm3Machine *m)
{
    int x;
    mm3_spill_reset(&m->spill);                       /* (host-only) */
    mm3_lag(m, MM3_LAG_DRAW, 0xFEu);
    ++R(ZFRAME95);
    ++R(0x4Fu);
    if ((R(ZFRAME95) & 1u) == 0u) {
        hp_bars(m);
        for (x = 0; x < 0x20; ++x) {
            R(0x96u) = (uint8_t)x;
            mm3_lag(m, MM3_LAG_DRAW, (uint8_t)x);
            if (R(O_FLAGS + (unsigned)x) & 0x80u) { draw_slot(m, (uint8_t)x); }
            mm3_lag(m, MM3_LAG_DRAWN, (uint8_t)x);
        }
        R(0x96u) = 0x20u;
    } else {
        for (x = 0x1F; x >= 0; --x) {
            R(0x96u) = (uint8_t)x;
            mm3_lag(m, MM3_LAG_DRAW, (uint8_t)x);
            if (R(O_FLAGS + (unsigned)x) & 0x80u) { draw_slot(m, (uint8_t)x); }
            mm3_lag(m, MM3_LAG_DRAWN, (uint8_t)x);
        }
        R(0x96u) = 0xFFu;
        hp_bars(m);
    }
    mm3_lag(m, MM3_LAG_DRAWN, 0xFFu);
}

void mm3_move_y_down(Mm3Machine *m, uint8_t x)      /* LF7A8 (speed negative: down) */
{
    unsigned s = (unsigned)R(O_YSUB + x) - R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) - R(O_VY + x) - ((s >> 8) & 1u);
    R(O_Y + x) = (uint8_t)s;
    if (R(O_Y + x) >= 0xF0u) {                        /* CMP set the carry: ADC $0F+1 */
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x10u);
        ++R(O_YSCR + x);
    }
}

void mm3_move_y_up(Mm3Machine *m, uint8_t x)        /* LF7C8 */
{
    unsigned s = (unsigned)R(O_YSUB + x) - R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) - R(O_VY + x) - ((s >> 8) & 1u);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) {                                  /* borrowed: SBC $0F with it, -$10 */
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x10u);
        --R(O_YSCR + x);
    }
}

void mm3_gravity(Mm3Machine *m, uint8_t x)          /* LF7E6 */
{
    unsigned s;
    if (x == 0u && R(0xB9u) != 0u) {                  /* in water: 1 frame in 3 */
        if (--R(0xB9u) != 0u) { return; }
    }
    s = (unsigned)R(O_VYSUB + x) - R(0x99u);
    R(O_VYSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_VY + x) - ((s >> 8) & 1u);
    R(O_VY + x) = (uint8_t)s;
    if (!(R(O_VY + x) & 0x80u)) { return; }
    if (R(O_VY + x) >= 0xF9u) { return; }             /* terminal speed */
    if (R(O_ANIM + x) == 0x13u) { return; }
    R(O_VY + x) = 0xF9u;
    R(O_VYSUB + x) = 0u;
}

void mm3_object_move_y(Mm3Machine *m, uint8_t x)     /* LF797 */
{
    if (R(O_VY + x) & 0x80u) { mm3_move_y_down(m, x); } else { mm3_move_y_up(m, x); }
    mm3_gravity(m, x);
}

void mm3_objects_draw_wait(Mm3Machine *m)
{
    mm3_objects_clear_oam(m);
    mm3_objects_draw(m);
    R(zscreen_pause_flag) = 0u;
    mm3_lag(m, MM3_LAG_WAIT, 0u);
    mm3_thread_wait(m);
    ++R(zscreen_pause_flag);
}

void mm3_objects_frame(Mm3Machine *m)
{
    uint8_t bank;
    R(0x5Au) = 0x80u;
    bank = R(zbank_data_2_undo);
    R(ZOAM) = 0x0Cu;
    mm3_objects_draw_wait(m);
    R(0x5Au) = 0u;
    R(zbank_data_1_undo) = 0x18u;
    R(zbank_data_2_undo) = bank;
    mm3_bankswitch(m);
}

/* ---- the dispatch (bank $1C $800C) -------------------------------------------- */

#define T_ROUTINE_LO  0x83C7u
#define T_ROUTINE_HI  0x84C7u
#define O_DIR         0x04A0u
#define O_HITS        0x0480u
#define O_ID          0x0320u

/* Routines $01/$1B/$2D/$40 (bank $1C $85C9): a shot flies; a player's
 * that finds a breakable block (Gemini Man's stage) breaks it: an egg ($27,
 * at most three) or a puff where it was, and the block's bit set. */
static void routine_shot(Mm3Machine *m, uint8_t x)
{
    uint8_t y, a;
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    if (x >= 0x10u) { return; }
    mm3_probe_vertical(m, x, 6u);
    if (R(0x41u) != 0x70u) { return; }
    a = (uint8_t)(R(O_X + x) - R(zscreen_xcoord_undo));
    if (a < 0x10u || a >= 0xF0u) { return; }
    if (m->wide_spawn != 0u && (R(O_XSCR + x) * 256L + R(O_X + x)) -
                               (R(0xF9u) * 256L + R(zscreen_xcoord_undo)) != (long)a) {
        return;                                       /* WIDE SPAWN: a shot in a wing breaks no block */
    }
    if (mm3_break_mark(m, x)) { return; }
    if (!mm3_free_slot_y(m, &y)) {                    /* @8628: at most three $27 */
        R(z01) = y;
        R(z00) = 0u;
        for (a = 0x1Fu; a != 0x0Fu; --a) {
            if ((R(O_FLAGS + a) & 0x80u) && R(O_ID + a) == 0x27u) { ++R(z00); }
        }
        y = R(z01);
        if (R(z00) != 3u) {
            mm3_spawn_child(m, x, y, 0x71u);
            R(O_ID + y) = 0x27u;
            R(O_X + y) = (uint8_t)((R(O_X + x) & 0xF0u) | 8u);
            R(O_XSCR + y) = R(O_XSCR + x);
            R(O_Y + y) = (uint8_t)((R(O_Y + x) & 0xF0u) | 8u);
            R(O_HITS + y) = 0u;
            R(O_FLAGS + x) = 0u;
            R(O_SPAWN + x) = 0xFFu;
            goto mark;
        }
    }
    mm3_set_anim(m, x, 0x71u);                        /* @8600: a puff in its place */
    R(O_ID + x) = 0u;
    R(O_X + x) = (uint8_t)((R(O_X + x) & 0xF0u) | 8u);
    R(O_Y + x) = (uint8_t)((R(O_Y + x) & 0xF0u) | 8u);
mark:                                                 /* @867C: the block's bit, broken */
    R(z00) = x;
    R(z01) = (uint8_t)((R(0x13u) & 1u) << 5);
    a = R(0x28u);
    y = (uint8_t)((a >> 1) | R(z01));
    R(0x0110u + y) |= RD(0xEB82u + (uint8_t)(((a << 2) & 4u) | R(0x03u)));
}

/* Routine $10 (bank $1C $940E): a piece of Mega Man's explosion flies
 * out, gone once off the screen's height. */
static void routine_piece(Mm3Machine *m, uint8_t x)
{
    unsigned s;
    uint8_t hi = (R(0x0420u + x) & 0x80u) ? 0xFFu : 0u;
    s = (unsigned)R(0x0340u + x) + R(0x0400u + x);
    R(0x0340u + x) = (uint8_t)s;
    s = (unsigned)R(0x0360u + x) + R(0x0420u + x) + (s >> 8);
    R(0x0360u + x) = (uint8_t)s;
    R(0x0380u + x) = (uint8_t)(R(0x0380u + x) + hi + (s >> 8));
    hi = (R(0x0460u + x) & 0x80u) ? 0xFFu : 0u;
    s = (unsigned)R(0x03A0u + x) + R(0x0440u + x);
    R(0x03A0u + x) = (uint8_t)s;
    s = (unsigned)R(0x03C0u + x) + R(0x0460u + x) + (s >> 8);
    R(0x03C0u + x) = (uint8_t)s;
    R(z00) = hi;
    if ((uint8_t)(R(0x03E0u + x) + hi + (s >> 8)) != 0u) { R(O_FLAGS + x) = 0u; }
}

/* L1C_811F: the shot ($10) glances off -- turned back and up, harmless
 * (routine $0F). */
static void reflect(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    (void)mm3_sfx_queue(m, 0x19u, x);
    y = R(0x10u);
    R(O_DIR + y) ^= 0x03u;
    R(O_VYSUB + y) = 0x00u;
    R(0x0460u + y) = 0xFCu;
    R(O_HITS + y) = 0x00u;
    R(O_ID + y) = 0x0Fu;
}

#define T_DAMAGE_LO   0x83AFu    /* by weapon: its damage table (bank $0A), by id */
#define T_DAMAGE_HI   0x83BBu
#define T_TOUCH_DMG   0xA000u    /* bank $0A: what touching an id costs Mega Man */
#define T_PIECE_VXSUB 0xD7E1u    /* a boss's explosion: the pieces' speeds (from slot $10) */
#define T_PIECE_VX    0xD7F1u
#define T_PIECE_VYSUB 0xD801u
#define T_PIECE_VY    0xD811u

/* @82AA: a boss's HP to the bar; at 0 he explodes (slots $10-$1F) and
 * Mega Man's victory begins (state $0C). */
static void boss_hp(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    R(0xB0u) = (uint8_t)((R(O_HP + x) & 0x1Fu) | 0x80u);
    if ((R(0xB0u) & 0x7Fu) != 0u) { return; }
    mm3_music_queue(m, 0xF2u, x);
    (void)mm3_sfx_queue(m, 0x17u, x);
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        mm3_spawn_child(m, x, y, (R(0x5Au) & 0x80u) ? 0x5Bu : 0x7Au);
        R(O_FLAGS + y) = 0x80u;
        R(O_SPRITE + y) = 0x90u;
        R(O_HITS + y) = 0u;
        R(O_ID + y) = 0x10u;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(0x0400u + y) = RD(T_PIECE_VXSUB + y);
        R(0x0420u + y) = RD(T_PIECE_VX + y);
        R(O_VYSUB + y) = RD(T_PIECE_VYSUB + y);
        R(0x0460u + y) = RD(T_PIECE_VY + y);
    }
    if (R(0x22u) == 0x03u) { R(zscreen_ycoord) = 0u; }
    R(0x0301u) = 0u;
    R(0x0302u) = 0u;
    R(0x0303u) = 0u;
    R(0x0520u) = 0u;
    if (R(0x22u) == 0x0Fu) {                          /* @8360: the teleporter room -- a big energy, the way back */
        if (R(0x30u) == 0x0Fu) { R(0x30u) = 0u; }
        R(0x030Fu) = 0x80u;
        R(0x058Fu) = 0x90u;
        R(0x036Fu) = R(O_X + x);
        R(0x038Fu) = R(O_XSCR + x);
        R(0x03CFu) = R(O_Y + x);
        R(0x03EFu) = 0u;
        R(0x05EFu) = 0u;
        R(0x05AFu) = 0u;
        R(0x048Fu) = 0u;
        R(0x04EFu) = 0u;
        R(0x044Fu) = 0u;
        R(0x046Fu) = 0u;
        R(0x050Fu) = 0u;
        R(0x05CFu) = 0xF9u;
        R(0x032Fu) = 0x64u;
        R(0x030Eu) = 0x80u;                           /* LE11A: the teleporter back */
        R(0x058Eu) = 0x90u;
        R(0x032Eu) = 0xEBu;
        R(0x05CEu) = 0x67u;
        R(0x05EEu) = 0u;
        R(0x05AEu) = 0u;
        R(0x03EEu) = 0u;
        R(0xB3u) = 0u;
        R(0x038Eu) = R(0xF9u);
        R(0x036Eu) = RD(0xDE72u + R(0x6Cu));
        R(0x03CEu) = (uint8_t)(RD(0xDE86u + R(0x6Cu)) & 0xF0u);
        R(0x04CEu) = (uint8_t)(R(0x6Cu) + 0x18u);
        R(0x6Eu) |= RD(0xDEBFu + R(0x6Cu));
        R(zchr_bank_data + 4u) = 0x0Cu;
        mm3_chr_bankswitch_update(m);
        return;
    }
    if (R(0x30u) == 0x0Eu) { return; }
    R(0x30u) = 0x0Cu;
    R(0x32u) = 0u;
    R(0x0500u) = 0u;
    R(0x0301u) = 0u;
    R(0x0302u) = 0u;
    R(0x0303u) = 0u;
    if (R(O_ANIM) != 0x01u) {
        R(O_ANIM) = 0x01u;
        R(O_FRAME) = 0u;
        R(O_TIMER) = 0u;
    }
}

/* L1C_8102 (full: its hittable test first) / L1C_8109 (bank $1C $8003):
 * Mega Man's shots against slot x.  Returns the carry: 1 = no hit taken. */
static int weapon_hit_at(Mm3Machine *m, uint8_t x, int full)
{
    uint8_t f5, dmg, id, a;
    if (full && !(R(O_HITS + x) & 0x60u)) { return 1; }
    if (m->ga.on) { mm3_ga_kill(m, x); }              /* L1C_8109: the gauntlet's kill (mm3_game.c) */
    if (R(O_ANIM) == 0xA3u) {                         /* @825E: Top Spin -- Mega Man is the weapon */
        if ((R(O_HITS + x) & 0x20u) || mm3_player_touch(m, x)) { return 1; }
        R(0x0Fu) = x;
        f5 = R(zbank_data_2_undo);
        R(zbank_data_2_undo) = 0x0Au;
        mm3_bankswitch(m);
        x = R(0x0Fu);
        id = R(O_ID + x);
        dmg = RD(((unsigned)RD(T_DAMAGE_HI) << 8 | RD(T_DAMAGE_LO)) + id);   /* the buster's table: its cost */
        a = (uint8_t)(R(0xA7u) & 0x1Fu);
        R(0xA7u) = (uint8_t)(((a >= dmg) ? (uint8_t)(a - dmg) : 0u) | 0x80u);
        R(0x30u) = 0x0Au;
        R(0x0500u) = 8u;
        R(z00) = RD(T_DAMAGE_LO + 5u);
        R(z01) = RD(T_DAMAGE_HI + 5u);
        dmg = RD(((unsigned)R(z01) << 8 | R(z00)) + id);
        goto damage;
    }
    if (mm3_shot_hit(m, x)) { return 1; }
    if (R(O_HITS + x) & 0x20u) { reflect(m, x); return 1; }
    (void)mm3_sfx_queue(m, 0x18u, x);
    f5 = R(zbank_data_2_undo);
    R(0x0Fu) = x;
    R(zbank_data_2_undo) = 0x0Au;
    mm3_bankswitch(m);
    R(z00) = RD(T_DAMAGE_LO + R(0xA0u));
    R(z01) = RD(T_DAMAGE_HI + R(0xA0u));
    id = R(O_ID + x);
    dmg = RD(((unsigned)R(z01) << 8 | R(z00)) + id);
    if (dmg == 0u) { reflect(m, x); goto restore; }
    if (R(0xA0u) == 0x08u && dmg == 0x58u) {          /* @817E: the Spark Shock holds it */
        uint8_t y = R(0x10u);
        R(0x5Au + y) = x;
        R(O_FLAGS + y) |= 1u;
        if (R(O_ANIM + y) != 0x9Du) {
            R(O_ANIM + y) = 0x9Du;
            R(O_FRAME + y) = 0u;
            R(O_TIMER + y) = 0u;
            R(0x0500u + y) = 0u;
            R(O_X + y) = R(O_X + x);
            R(O_XSCR + y) = R(O_XSCR + x);
            R(O_Y + y) = R(O_Y + x);
        }
        goto restore;
    }
damage:
    if ((R(O_HP + x) & 0xE0u) == 0u) {                /* @81C0: not flashing */
        a = (R(O_HP + x) >= dmg) ? (uint8_t)(R(O_HP + x) - dmg) : 0u;
        R(O_HP + x) = a;
        if (a == 0u && id != 0x52u && id != 0x53u) { /* dead: the explosion */
            mm3_set_anim(m, x, (R(0x5Au) & 0x80u) ? 0x59u : 0x71u);
            R(O_HITS + x) = 0u;
            R(O_ID + x) = (id == 0x30u) ? 0x00u : 0x7Au;
            R(O_SPRITE + x) = 0x90u;
        }
        if (R(O_HP + x) != 0u) {                      /* @8207: hurt, it flashes */
            if (!(R(O_FLAGS + x) & 0x40u)) {
                R(O_HP + x) |= 0x20u;
            } else if (R(0x22u) == 0x0Fu || R(0x22u) < 0x0Cu) {
                R(O_HP + x) |= 0xE0u;
            }
        }
    }
    if (R(0xA0u) != 0x05u) {                          /* @822F: the shot is spent */
        R(O_FLAGS + R(0x10u)) = 0u;
        if (R(0xA0u) == 0x01u) {
            R(0x0301u) = 0u;
            R(0x0302u) = 0u;
            R(0x0303u) = 0u;
        }
    }
restore:                                              /* @824D */
    R(zbank_data_2_undo) = f5;
    mm3_bankswitch(m);
    x = R(0x0Fu);
    if (R(O_FLAGS + x) & 0x40u) { boss_hp(m, x); }
    return 0;
}

static void weapon_hit(Mm3Machine *m, uint8_t x) { (void)weapon_hit_at(m, x, 1); }

int mm3_weapon_hit_body(Mm3Machine *m, uint8_t x) { return weapon_hit_at(m, x, 0); }

static void touch(Mm3Machine *m, uint8_t x);
void mm3_touch(Mm3Machine *m, uint8_t x) { touch(m, x); }

/* L1C_8097: slot x touching Mega Man hurts him (state 6) -- or kills him. */
static void touch(Mm3Machine *m, uint8_t x)
{
    uint8_t f5;
    if (R(O_ANIM) == 0xA4u) { return; }
    R(0x0Fu) = x;
    f5 = R(zbank_data_2_undo);
    R(zbank_data_2_undo) = 0x0Au;
    mm3_bankswitch(m);
    x = R(0x0Fu);
    if (R(0x39u) == 0u && R(0x30u) != 0x06u && R(0x30u) != 0x0Eu && R(0x30u) != 0x0Cu &&
        !mm3_player_touch(m, x)) {
        R(0x30u) = 0x06u;
        (void)mm3_sfx_queue(m, 0x16u, x);
        if ((R(0xA2u) & 0x1Fu) != 0u) {
            uint8_t hp = (uint8_t)(R(0xA2u) & 0x1Fu), d = RD(T_TOUCH_DMG + R(O_ID + x));
            uint8_t a = (uint8_t)(hp - d);
            R(0xA2u) = (uint8_t)(a | 0x80u);
            if (a == 0u || hp < d) {
                R(0xA2u) = 0x80u;
                R(0x30u) = 0x0Eu;
                (void)mm3_sfx_queue(m, 0xF2u, x);
                (void)mm3_sfx_queue(m, 0x17u, x);
            }
        }
    }
    R(zbank_data_2_undo) = f5;
    mm3_bankswitch(m);
}

void mm3_objects_dispatch(Mm3Machine *m)
{
    uint8_t x;
    R(0x99u) = 0x55u;
    R(0xEFu) = 1u;
    for (x = 1u; x < 0x20u; x = ++R(0xEFu)) {
        uint8_t y, id;
        int c;
        y = (x == R(0x5Bu)) ? 1u : (x == R(0x5Cu)) ? 2u : 0u;
        if (y != 0u) {                                /* @8060: a slot a shot is stuck to */
            R(0x5Au + y) = 0u;
            if (!mm3_shot_hit(m, x)) {
                R(0x5Au + R(0x10u)) = x;
                R(O_TIMER + x) = 0u;
            }
            goto touches;
        }
        if (!(R(O_FLAGS + x) & 0x80u)) { continue; }
        id = R(O_ID + x);
        if (id >= 0xE0u) { y = 0x12u; }
        else if ((id >> 4) >= 0x0Au) { y = (uint8_t)((id >> 4) - 6u); }
        else { y = 0x1Du; }
        c = y >= R(zbank_data_2_undo);                /* CPY $F5: the carry the routine gets */
        if (y != R(zbank_data_2_undo)) {
            R(zbank_data_2_undo) = y;
            mm3_bankswitch(m);
        }
        R(z00) = RD(T_ROUTINE_LO + id);
        R(z01) = RD(T_ROUTINE_HI + id);
        switch (id) {
        case 0x00: case 0x1Cu: case 0x3Fu: case 0x54u: case 0x55u: case 0x57u: case 0x60u: case 0x6Bu:
        case 0x6Fu: case 0x72u: case 0x76u: case 0x77u: case 0x7Bu: case 0x7Cu: case 0x7Du: case 0x7Eu:
        case 0x7Fu: case 0x98u: case 0x99u: case 0x9Au: case 0x9Bu: case 0x9Cu: case 0x9Du: case 0x9Eu:
        case 0x9Fu:
            break;                                    /* $85C7/$85C8: RTS -- markers */
        case 0x01: case 0x1Bu: case 0x2Du: case 0x3Cu: case 0x40u: case 0x41u: case 0x51u: routine_shot(m, x); break;
        case 0x10: routine_piece(m, x); break;
        case 0x11:                                    /* $9409: a piece of the new weapon, gone at him */
            if (!mm3_player_touch(m, x)) { R(O_FLAGS + x) = 0u; } else { routine_piece(m, x); }
            break;
        default:
            if (!mm3_enemy(m, x, id, c)) { (void)MM3_FAULT_WHAT(m, id); }   /* not lifted yet */
            break;
        }
        if (x < 0x10u || R(O_ID + x) == 0u) { continue; }
        weapon_hit(m, x);
touches:                                              /* @8083 */
        if (R(O_HITS + x) & 0x80u) { touch(m, x); }
    }
}
