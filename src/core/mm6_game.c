/* mm6_game.c -- Mega Man 6's stage: thread 0 from $CD49, the stage's
 * start and frame loop, the energy bars, the spawner and the CHR of the
 * screens ahead (bank $3A), the screen objects (bank $39).  See
 * mm6_game.h. */
#include "core/mm6_game.h"

#include "core/mm6_after.h"
#include "core/mm6_boss.h"
#include "core/mm6_castle.h"
#include "core/mm6_enemies.h"
#include "core/mm6_objects.h"
#include "core/mm6_player.h"
#include "core/mm6_stage.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define WR(a, v)  mm6_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]
#define J(call)   MM6_JSR(m, call)

static uint8_t ind(Mm6Machine *m, uint8_t zp, uint8_t y)
{
    uint16_t p = (uint16_t)(R(zp) | (R((uint8_t)(zp + 1u)) << 8));
    return RD((uint16_t)(p + y));
}

/* ---- the machine's routines with their registers --------------------------------- */

static void w_chr(Mm6Machine *m, Mm6Regs *r, uint8_t a)     /* $CAA4 */
{
    int direct = R(0xFD) == 0u;
    J(mm6_chr(m, a, r->x));
    r->a = a;
    if (direct) { r->y = 0x10u; }
}

static void w_pal(Mm6Machine *m, Mm6Regs *r, uint8_t a)     /* $C9EF */
{
    J(mm6_palette(m, a, r->x, r->y));
    r->a = a;
}

/* ---- the energy bars ($CF4A, $CFCA) ------------------------------------------------ */

/* $CFCA: a bar of 7 cells ($01: the energy, $80 up: none) at X $02, from
 * Y $48 up to $03, attribute $04, into OAM at Y ($8C: odd when full). */
static void bar(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y = r->y, x;
    if (y & 1u) { return; }
    R(0x00) = 0x48u;
    if (!(R(0x01) & 0x80u)) {
        x = (uint8_t)(R(0x01) >> 2);
        if (x != 0u) {
            do {
                R(0x0201u + y) = 0x84u;
                R(0x0200u + y) = R(0x00);
                R(0x00) = (uint8_t)(R(0x00) - 8u);
                R(0x0203u + y) = R(0x02);
                R(0x0202u + y) = R(0x04);
                y = (uint8_t)(y + 4u);
                if (y == 0u) { ++R(0x8C); r->x = x; r->y = y; r->a = R(0x04); return; }
            } while (--x != 0u);
            r->x = x;
        }
        R(0x0201u + y) = (uint8_t)((R(0x01) & 3u) + 0x81u);
        R(0x0200u + y) = R(0x00);
        R(0x00) = (uint8_t)(R(0x00) - 8u);
        R(0x0203u + y) = R(0x02);
        R(0x0202u + y) = R(0x04);
        y = (uint8_t)(y + 4u);
        if (y == 0u) { ++R(0x8C); r->y = y; r->a = R(0x04); return; }
    }
    for (;;) {                                        /* $D021: the empty cells */
        if (R(0x00) == R(0x03)) {
            R(0x8C) = y;
            r->a = R(0x00);
            r->y = y;
            return;
        }
        R(0x0201u + y) = 0x9Fu;
        R(0x0200u + y) = R(0x00);
        R(0x00) = (uint8_t)(R(0x00) - 8u);
        R(0x0203u + y) = R(0x02);
        R(0x0202u + y) = R(0x04);
        y = (uint8_t)(y + 4u);
        if (y == 0u) { ++R(0x8C); r->y = y; r->a = R(0x04); return; }
    }
}

/* The "no flicker" spill (mm3_video.h, mm6_objects.c): with OAM full ($8C
 * odd) the ROM's bars draw nothing; with mm3_video_nolimit on they go to
 * m->spill instead -- $CFCA's cells over locals, nothing in RAM moved. */
static void spill_bar(Mm6Machine *m, uint8_t e, uint8_t xpos, uint8_t stop, uint8_t attr)
{
    uint8_t yl = 0x48u, n;
    if (!(e & 0x80u)) {
        for (n = (uint8_t)(e >> 2); n != 0u; --n) {
            mm3_spill_add(&m->spill, &m->ram[0x200], yl, 0x84u, attr, xpos);
            yl = (uint8_t)(yl - 8u);
        }
        mm3_spill_add(&m->spill, &m->ram[0x200], yl, (uint8_t)((e & 3u) + 0x81u), attr, xpos);
        yl = (uint8_t)(yl - 8u);
    }
    for (n = 0u; yl != stop && n < 32u; ++n) {        /* (n: a bound the ROM's loop has not) */
        mm3_spill_add(&m->spill, &m->ram[0x200], yl, 0x9Fu, attr, xpos);
        yl = (uint8_t)(yl - 8u);
    }
}

/* $CF4A's bars into the spill, as mm6_hud would draw them now. */
static void spill_hud(Mm6Machine *m)
{
    uint8_t x, a, stop;
    if (!mm3_video_nolimit || !(R(0x8C) & 1u) || !m->spill.wrapped) { return; }
    if (R(0x0642) != 0u) { spill_bar(m, R(0x03ED), 0x28u, 0x10u, 3u); }
    spill_bar(m, R(0x03E5), 0x18u, 0x10u, 1u);
    x = R(0x0699);
    if (x != 0u) { spill_bar(m, R(0x0688u + x), 0x10u, 0x10u, 0u); return; }
    stop = 0x28u;
    a = R(0xA5);
    x = R(0x9B);
    if (x != 0u) {
        if (--x == 0u) {
            a = R(0x9C);
            if (R(0x9D) == 0u && !(R(0xF3) & 1u) && (uint8_t)(a + 1u) < 0x14u) { a = (uint8_t)(a + 1u); }
            stop = 0x20u;
        }
        spill_bar(m, a, 0x10u, stop, 0u);
    }
}

void mm6_hud(Mm6Machine *m, Mm6Regs *r)
{
    spill_hud(m);                                      /* (host-only) */
    r->y = R(0x8C);
    R(0x05) = 0xFFu;
    if (R(0x0642) != 0u) {                             /* Rush's */
        R(0x01) = R(0x03ED);
        R(0x02) = 0x28u;
        R(0x03) = 0x10u;
        R(0x04) = 3u;
        J(bar(m, r));
    }
    R(0x01) = R(0x03E5);                               /* his */
    R(0x02) = 0x18u;
    R(0x03) = 0x10u;
    R(0x04) = 1u;
    J(bar(m, r));
    r->x = R(0x0699);
    if (r->x != 0u) {                                  /* the weapon's */
        R(0x01) = R(0x0688u + r->x);
        R(0x02) = 0x10u;
        R(0x04) = 0u;
        J(bar(m, r));                                  /* JMP $CFCA */
        return;
    }
    R(0x03) = 0x28u;
    r->a = R(0xA5);
    r->x = R(0x9B);
    if (r->x != 0u) {                                  /* an adaptor's */
        --r->x;
        if (r->x == 0u) {
            if (R(0x9D) == 0u && !(R(0xF3) & 1u)) {
                ++R(0x9C);
                if (R(0x9C) >= 0x14u) { --R(0x9C); }
            }
            R(0x03) = 0x20u;
            r->a = R(0x9C);
        }
        R(0x01) = r->a;
        R(0x02) = 0x10u;
        R(0x04) = 0u;
        J(bar(m, r));
    }
    r->x = R(0x8F);
}

/* $D1D4: the sprites and the bars, the bars first on even frames. */
static void frame_sprites(Mm6Machine *m, Mm6Regs *r)
{
    R(0x8C) = 0u;
    if (R(0xF3) & 1u) {
        J(mm6_draw_sprites_from(m, r));
        r->a = (uint8_t)(R(0x8C) >> 1);
        if (R(0x8C) & 1u) { spill_hud(m); return; }   /* (the spill: host-only) */
        J(mm6_hud(m, r));
    } else {
        J(mm6_hud(m, r));
        J(mm6_draw_sprites_from(m, r));
    }
}

/* ---- the spawner (bank $3A $8120, far $40) --------------------------------------- */

/* $81A7: list entry Y's object, if not taken ($0650 bits): the stage's
 * screen objects (type $80) into slot 22; any other takes a free slot
 * ($E590) -- none with the spawner off (MM6_NO_SPAWN: refused, as if no
 * slot were free). */
static void spawn_entry(Mm6Machine *m, uint8_t y, Mm6Regs *r)
{
    uint8_t x, a;
    x = (uint8_t)(y & 7u);
    R(0x08) = RD(0xDFB1u + x);
    x = (uint8_t)(y >> 3);
    a = (uint8_t)(R(0x0650u + x) & R(0x08));
    r->x = x;
    r->a = a;
    if (a != 0u) { return; }
    x = 0x16u;
    r->x = x;
    a = ind(m, 0x7E, y);
    r->a = a;
    if (a != 0x80u) {
        int c;
        if (m->no_spawn) { return; }                  /* (the knob: SEC NOP NOP) */
        r->y = y;
        J(c = mm6_spawn_slot(m, r));                  /* $E590 */
        if (c) { return; }
        x = r->x;
    }
    R(0x046Fu + x) = ind(m, 0x74, y);
    R(0x04B4u + x) = 0u;
    R(0x0486u + x) = ind(m, 0x78, y);
    R(0x04CBu + x) = ind(m, 0x7C, y);
    R(0x03FCu + x) = y;
    a = ind(m, 0x7E, y);
    R(0x03A0u + x) = a;
    r->y = a;
    r->x = x;
    J(mm6_spawn(m, r));
    R(0x04B4u + x) = 0u;
    r->a = 0u;
}

/* Wide spawn: list entry y (pointers zs, zx: $74/$78, or $76/$7A for the
 * entry before) a screen object ($80) past the stock edge e -- held there:
 * slot 22 and the room ($71) change as the ROM's, at its edges. */
static int wide_hold(Mm6Machine *m, uint8_t zs, uint8_t zx, uint8_t y, uint8_t ty, unsigned e, int right)
{
    unsigned wx;
    if (m->wide_spawn == 0u || ind(m, 0x7E, ty) != 0x80u) { return 0; }
    wx = ((unsigned)ind(m, zs, y) << 8) | ind(m, zx, y);
    return right ? wx > e : wx < e;
}

static void spawner(Mm6Machine *m, Mm6Regs *r)
{
    unsigned s, e_right, e_left;
    uint8_t y, a;
    s = (unsigned)R(0x56) + 0xFEu;
    R(0x02) = (uint8_t)s;
    R(0x03) = (uint8_t)(R(0x57) + (s >> 8));
    s = (unsigned)R(0x56) + 8u;
    R(0x00) = (uint8_t)s;
    R(0x01) = (uint8_t)(R(0x57) + (s >> 8));
    e_right = ((unsigned)R(0x03) << 8) | R(0x02);
    e_left  = ((unsigned)R(0x01) << 8) | R(0x00);
    if (m->wide_spawn) {                              /* (wide spawn: the edges at the 400-px view's, 16-bit) */
        int lo, hi;
        long c = ((long)R(0x57) << 8) | R(0x56), e;
        mm6_wide_window(m, &lo, &hi);
        e = c + hi - 2;                               /* (the stock: $FE, 8 -- 2 in, 4 in from the culls) */
        if (e > 0xFFFFL) { e = 0xFFFFL; }
        R(0x02) = (uint8_t)e;
        R(0x03) = (uint8_t)(e >> 8);
        e = c + lo + 4;
        if (e < 0L) { e = 0L; }
        R(0x00) = (uint8_t)e;
        R(0x01) = (uint8_t)(e >> 8);
    }
    r->a = (uint8_t)(R(0x70) & 1u);
    if (r->a != 0u) {
        for (;;) {                                     /* $8140: ahead, to the right */
            y = R(0x0649);
            r->y = y;
            a = R(0x03);
            r->a = a;
            if (a < ind(m, 0x74, y)) { break; }
            if (a == ind(m, 0x74, y)) {
                a = R(0x02);
                r->a = a;
                if (a < ind(m, 0x78, y)) { break; }
            }
            if (wide_hold(m, 0x74, 0x78, y, y, e_right, 1)) { break; }
            J(spawn_entry(m, y, r));
            if (m->faults) { return; }
            if (++R(0x0649) == 0u) { break; }         /* (BNE: never 0 in a list) */
        }
        y = R(0x064A);                                 /* $8159: behind */
        for (;;) {
            a = R(0x01);
            r->a = a;
            if (a < ind(m, 0x74, y)) { break; }
            if (a == ind(m, 0x74, y)) {
                a = R(0x00);
                r->a = a;
                if (a < ind(m, 0x78, y)) { break; }
            }
            if (++y == 0u) { break; }
        }
        R(0x064A) = y;
        r->y = y;
        return;
    }
    for (;;) {                                         /* $8171: ahead, to the left */
        y = R(0x064A);
        r->y = y;
        if (y == 0u) { break; }
        a = ind(m, 0x76, y);
        r->a = a;
        if (a < R(0x01)) { break; }
        if (a == R(0x01)) {
            a = ind(m, 0x7A, y);
            r->a = a;
            if (a < R(0x00)) { break; }
        }
        if (wide_hold(m, 0x76, 0x7A, y, (uint8_t)(y - 1u), e_left, 0)) { break; }
        --y;
        J(spawn_entry(m, y, r));
        if (m->faults) { return; }
        if (--R(0x064A) == 0u) { break; }
    }
    y = R(0x0649);                                     /* $818D */
    r->y = y;
    if (y != 0u) {
        for (;;) {
            a = ind(m, 0x76, y);
            r->a = a;
            if (a < R(0x03)) { break; }
            if (a == R(0x03)) {
                a = ind(m, 0x7A, y);
                r->a = a;
                if (a < R(0x02)) { break; }
            }
            if (--y == 0u) { break; }
        }
    }
    R(0x0649) = y;
    r->y = y;
}

/* ---- the CHR of the screens ahead (bank $3A $822F, $8250, $826F) ------------------ */

/* $826F: every object type of screen Y's list entries ($74 the screens,
 * $7E the types), its CHR set (the byte 4 before its code) queued unless
 * already there ($07E8-$07EF: the ring's, then the new ones). */
static void screen_objects_chr(Mm6Machine *m, uint8_t y, Mm6Regs *r)
{
    uint8_t a, x = r->x;
    R(0x12) = 7u;
    R(0x11) = y;
    {
        int k;
        for (k = 7; k >= 0; --k) { R(0x07E8u + (unsigned)k) = R(0x07F0u + (unsigned)k); }
    }
    y = 0xFFu;
    for (;;) {
        ++y;
        a = ind(m, 0x74, y);
        if (a & 0x80u) { break; }
        if (a < R(0x11)) { continue; }
        if (a != R(0x11)) { break; }
        a = ind(m, 0x7E, y);
        if (a == 0x80u) { continue; }
        x = a;
        R(0x08) = RD(0x82C9u + x);
        R(0x09) = (uint8_t)(RD(0x83C9u + x) - 1u);
        m->sp = (uint8_t)(m->sp - 1u);                 /* TYA PHA */
        {
            uint8_t k;
            m->sp = (uint8_t)(m->sp - 2u);             /* JSR $CC67: the byte from its bank */
            mm6_bank_push(m, RD(0x84C9u + x), x);
            a = ind(m, 0x08, 0xFCu);
            (void)mm6_bank_pop(m, a, x);
            m->sp = (uint8_t)(m->sp + 2u);
            if (a != 0u) {
                for (k = 0u; k < 8u; ++k) {
                    if (R(0x07E8u + (7u - k)) == a) { break; }
                }
                if (k == 8u) {
                    x = R(0x12);
                    if (!(x & 0x80u)) {
                        R(0x07E8u + x) = a;
                        --R(0x12);
                    }
                    r->x = x;
                    w_chr(m, r, a);
                }
            }
        }
        m->sp = (uint8_t)(m->sp + 1u);                 /* PLA TAY */
    }
    r->a = a;
    r->x = x;
    r->y = y;
}

static void chr_ahead(Mm6Machine *m, Mm6Regs *r)      /* $822F */
{
    uint8_t y;
    r->a = R(0x0680);
    if (r->a == R(0x57)) { return; }
    r->a = R(0x56);
    if (r->a == 0u) { return; }
    y = R(0x57);
    R(0x0680) = y;
    r->y = y;
    if (r->a < 7u) {
        J(screen_objects_chr(m, (uint8_t)(y + 1u), r));
        return;
    }
    if (r->a < 0xF8u) { return; }
    J(screen_objects_chr(m, y, r));
}

static void chr_screen(Mm6Machine *m, Mm6Regs *r)     /* $8250: from screen Y, the list indexes too */
{
    uint8_t y = r->y, i;
    m->sp = (uint8_t)(m->sp - 1u);                     /* TYA PHA */
    R(0x11) = y;
    if (R(0x70) == 2u) { ++R(0x11); }
    i = 0xFFu;
    for (;;) {
        uint8_t a;
        ++i;
        a = ind(m, 0x74, i);
        if (a & 0x80u) { break; }
        if (a == R(0x11)) {
            R(0x0649) = i;
            R(0x064A) = i;
            break;
        }
    }
    m->sp = (uint8_t)(m->sp + 1u);
    screen_objects_chr(m, y, r);
}

/* Bank $3B $BA3F (far $47): the weapons of the beaten, by $0692-$0695,
 * marked full ($0688 + n = $1B); Beat's too when all four have bit 2. */
static void beaten_marks(Mm6Machine *m, Mm6Regs *r)
{
    int y;
    uint8_t x = r->x, a;
    r->a = R(0x51);
    if (r->a >= 9u) { return; }
    for (y = 0x0B; y >= 0; --y) {
        x = RD(0xBA79u + (unsigned)y);
        R(0x00) = R(0x0692u + x);
        a = (uint8_t)(RD(0xBA85u + (unsigned)y) & R(0x00));
        if (a != 0u) {
            x = RD(0xBA91u + (unsigned)y);
            R(0x0688u + x) = 0x1Bu;
        }
    }
    r->x = x;
    r->y = 0xFFu;
    a = (uint8_t)(R(0x0692) & R(0x0693) & R(0x0694) & R(0x0695) & 4u);
    r->a = a;
    if (a != 0u) {
        R(0x0691) = 0x1Bu;
        r->a = 0x1Bu;
    }
}

int mm6_game_far(Mm6Machine *m, uint32_t target, Mm6Regs *r)
{
    switch (target) {
    case 0x3A8120u: spawner(m, r); return 1;
    case 0x3A822Fu: chr_ahead(m, r); return 1;
    case 0x3A8250u: chr_screen(m, r); return 1;
    case 0x3BBA3Fu: beaten_marks(m, r); return 1;
    default: return 0;
    }
}

/* ---- the stage's start ($CE58, $CDC3, $DBD7, $DC66) ----------------------------- */

/* $CE58: Rush's energy off, the checkpoint and its CHR/palette cleared,
 * the taken ($0650) and broken ($0340) bits cleared, far $47. */
static void stage_reset(Mm6Machine *m, Mm6Regs *r)
{
    int x;
    R(0x0642) = 0u;
    R(0xEF) = 0u;
    R(0x0686) = 0u;
    R(0x0684) = 0u;
    R(0x06A0) = 0u;
    R(0x0685) = 0u;
    R(0x069E) = 0u;
    for (x = 0x1F; x >= 0; --x) {                      /* $CE4A */
        R(0x0650u + (unsigned)x) = 0u;
        R(0x0340u + (unsigned)x) = 0u;
    }
    r->a = 0u;
    r->x = 0xFFu;
    mm6_far(m, 0xCE71u, r);
}

/* $DC66: the stage's CHR, then the screen drawn: 30 rows from the camera
 * ($56-$59), each straight to the PPU ($C7DE). */
static void screen_draw(Mm6Machine *m, Mm6Regs *r)
{
    unsigned s;
    w_chr(m, r, R(0x064E));
    r->a = R(0x064F);
    if (r->a != 0u) { w_chr(m, r, r->a); }
    R(0xF7) = R(0x56);
    s = (unsigned)R(0x56) + 4u;
    R(0x4D) = (uint8_t)s;
    R(0x4F) = (uint8_t)(R(0x57) + (s >> 8));
    R(0xF9) = R(0x58);
    R(0x4E) = R(0x58);
    R(0x50) = R(0x59);
    R(0x07) = 0x1Eu;
    do {
        J(mm6_nt_addr(m));
        J(mm6_map_ptr(m));
        J(mm6_row_build(m, r));
        R(0x4E) = (uint8_t)(R(0x4E) + 8u);
        if (R(0x4E) >= 0xEFu) {
            R(0x4E) = 0u;
            ++R(0x50);
        }
        J(mm6_ppu_column(m));
        mm6_lag(m);
    } while (--R(0x07) != 0u);
    r->a = 0u;
    if (R(0xEF) != 0u) {                              /* $DCBA: the boss door, shut */
        R(0x07) = 0x60u;
        R(0x06) = 4u;
        do {
            R(0x80) = 0xFFu;
            R(0x4E) = R(0x07);
            R(0x07) = (uint8_t)(R(0x07) + 0x10u);
            R(0x4D) = 0u;
            J(mm6_nt_addr(m));
            J(mm6_door_block(m));
        } while (--R(0x06) != 0u);
        r->x = (uint8_t)(R(0x47) - 0x0Eu);           /* (R6: X as $D92E's $CBE9 left it) */
    }
}

void mm6_screen_draw(Mm6Machine *m, Mm6Regs *r)      /* $DC66 (R5: the weapon menu's way back) */
{
    screen_draw(m, r);
}

/* $DBD7: stage A ($51): the objects reset, its palette and music, the
 * banks and tables ($DF21-$DF81), threads 1 and 2 stopped, rendering
 * off, the camera at screen $0684, the CHR ahead, the screen drawn. */
static void stage_load(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a = r->a, y, fd;
    m->sp = (uint8_t)(m->sp - 1u);                     /* PHA */
    y = a;
    R(0x51) = a;
    R(0x063D) = (uint8_t)(a & 7u);
    fd = R(0xFD);
    m->sp = (uint8_t)(m->sp - 1u);
    r->a = fd;
    r->y = y;
    mm6_far(m, 0xDBE3u, r);
    w_pal(m, r, RD(0xDF91u + y));
    R(0xDC) = RD(0xDFA1u + y);
    R(0x03E5) = 0x1Bu;
    R(0x6E) = RD(0xDF51u + y);
    R(0x6F) = RD(0xDF21u + y);
    R(0x52) = RD(0xDF31u + y);
    R(0x53) = RD(0xDF41u + y);
    R(0x67) = RD(0xDF71u + y);
    R(0x63) = RD(0xDF61u + y);
    R(0x064E) = RD(0xDF81u + y);
    mm6_thread_kill(m, 1u);
    mm6_thread_kill(m, 2u);
    R(0xFD) = 0u;
    WR(0x2001, 0u);
    R(0xF0) = 0u;
    R(0x9B) = 0u;
    R(0x067B) = 0u;
    R(0xF4) = 0u;
    R(0x067A) = 0u;
    R(0x56) = 0u;
    R(0xF7) = 0u;
    R(0x4D) = 0u;
    R(0x59) = 0u;
    R(0x58) = 0u;
    R(0xF9) = 0u;
    R(0xFA) = 0u;
    R(0x4F) = 0u;
    R(0x57) = R(0x0684);
    r->a = R(0x57);
    r->y = R(0x57);
    mm6_far(m, 0xDC4Eu, r);
    R(0x0680) = 0xFFu;
    J(screen_draw(m, r));
    R(0x8C) = 0u;                                      /* $E1DD */
    J(mm6_draw_sprites_from(m, r));
    R(0xFD) = fd;
    R(0xFB) = 1u;
    m->sp = (uint8_t)(m->sp + 2u);
    r->a = a;
}

void mm6_stage_load(Mm6Machine *m, Mm6Regs *r)
{
    stage_load(m, r);
}

/* $CDC3: the stage's (re)start. */
static void stage_begin(Mm6Machine *m, Mm6Regs *r)
{
    if (R(0x51) == 7u) {
        R(0x0358) = 0u;
    }
    while (R(0x07F8) != R(0x07F9)) {                   /* thread 3's ring emptied */
        J(mm6_wait1(m));
    }
    w_chr(m, r, 0x00u);
    w_chr(m, r, 0x01u);
    R(0xEF) = R(0x0642);
    if (R(0x51) == 0x0Eu) {
        R(0x0642) = 0u;
        R(0xEF) = 0u;
    }
    r->y = R(0x51);
    {                                                  /* $F52F */
        uint8_t y = r->y, beaten = 0u;
        R(0x00) = RD(0xF6B7u + y);
        if (y < 8u) { beaten = (R(0x0692u + RD(0xF6AFu + y)) & R(0x00)) != 0u; }
        r->a = r->x;
        if (beaten) { R(0x06A0) = 1u; r->a = 1u; }
    }
    R(0x064F) = R(0x0685);
    r->a = R(0xFD);
    J(mm6_nt_clear(m));
    r->x = 0u;
    r->y = 0u;
    r->a = R(0x51);
    J(stage_load(m, r));
    r->y = 3u;
    r->x = 0u;
    mm6_far(m, 0xCE16u, r);                            /* Mega Man's object (type 3) into slot 0 */
    R(0x9F) = 0x80u;
    R(0x0486) = 0x80u;
    r->a = R(0x0686);
    if (r->a != 0u) { w_pal(m, r, r->a); }
    R(0xAE) = 9u;
    w_pal(m, r, 9u);
    R(0x0699) = 0u;
    R(0x0642) = 0u;
    R(0x06A2) = 0u;
    R(0x06A3) = 0u;
    R(0x0682) = 0u;
    R(0x06A4) = 0u;
    R(0x06AB) = 0x5Au;
    r->a = 0x5Au;
}

/* ---- thread 0: the stage ---------------------------------------------------------- */

/* The Boss Gauntlet's rooms (tools/mm6_knobs.lua's BOSS_ROOMS, measured on
 * the ROM's own entries: tools/mm6_tapes/<stage>_boss.rle): $0684-$0686 --
 * the room's screen, its CHR ($064F there), the palette the corridor left
 * ($0686 there) -- by stage $51 (Blizzard, Wind, Plant, Flame, Yamato,
 * Tomahawk, Knight, Centaur). */
static const uint8_t k_boss_rooms[8][3] = {
    { 0x18u, 0x84u, 0x1Cu }, { 0x15u, 0x8Eu, 0x3Du }, { 0x17u, 0x93u, 0x32u }, { 0x17u, 0x87u, 0x1Fu },
    { 0x17u, 0x98u, 0x5Du }, { 0x17u, 0x95u, 0x95u }, { 0x17u, 0x00u, 0x7Bu }, { 0x1Au, 0x00u, 0xA9u },
};

/* And the palette set the walk-in lays over $0686's once in the room (0:
 * none): Centaur Man's, $AA (BG palette 2 = $0F $2B $1B $0A: his room's
 * objects' set, which the screen object loads ahead from screen $19 --
 * tools/walkin_check.py 6 found the knob's room without it).  Applied at
 * $CD4F, past the stage start's palettes, as $C9EF writes it. */
static const uint8_t k_boss_room_pal[8] = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0xAAu };

/* $C9EF's effect for palette set a (bank $37 -- $28 with $06A0 -- $9000/
 * $9100): its colours into $0360 + its offset, $46 counted. */
static void boss_room_pal(Mm6Machine *m, uint8_t a)
{
    const uint8_t *b = &m->rom.prg[(R(0x06A0) != 0u ? 0x28u : 0x37u) * 0x2000u];
    unsigned p = ((unsigned)b[0x1000u + a] | ((unsigned)b[0x1100u + a] << 8)) - 0x8000u;
    uint8_t x = b[p], y = 1u, v;
    do {
        v = b[p + y];
        if (v & 0x40u) { R(0x0360u + x) = 0x0Fu; ++x; }
        if (v & 0x80u) { y = 0xFFu; }
        R(0x0360u + x) = (uint8_t)(v & 0x3Fu);
        ++x;
    } while (++y != 0u);
    ++R(0x46);
}

/* The test knobs (tools/mm6_knobs.lua), as the stage starts the first
 * time ($CD4C): the warp's checkpoint, the enemies' entries taken; the
 * Boss Gauntlet's room (MM6_BOSS_ROOM): the camera's checkpoint on his
 * room, $0642 = $60 ($EF: the door shut behind), the weapons and Beat
 * full. */
static void knobs(Mm6Machine *m)
{
    if (m->boss_room) {
        uint8_t st = R(0x51);
        unsigned a;
        m->boss_room = 0u;
        m->boss_step = 2u;
        m->boss_adapt = 1u;
        if (st < 8u) {
            R(0x0684) = k_boss_rooms[st][0];
            R(0x0685) = k_boss_rooms[st][1];
            R(0x0686) = k_boss_rooms[st][2];
            R(0x0642) = 0x60u;
            for (a = 0x0689u; a <= 0x0691u; ++a) { R(a) = 0x1Bu; }
        }
    }
    if (m->ac >= 0) {                                 /* (R6: MM6_AC, tools/mm6_knobs.lua) */
        uint8_t y, k, b;
        for (y = 0u; y < 8u; ++y) {
            if (!((unsigned)m->ac & (1u << y))) { continue; }
            for (k = 0u; k < 4u; ++k) {
                b = (uint8_t)(m->rom.prg[0x39u * 0x2000u + 0x0EDCu + y] + k);
                R(0x0340u + (b >> 3)) |= m->rom.prg[0x3Eu * 0x2000u + 0x1FB1u + (b & 7u)];
            }
        }
        if (R(0x0348) == 0xFFu && R(0x0349) == 0xFFu && R(0x034A) == 0xFFu && R(0x034B) == 0xFFu) { R(0x034C) = 0xFFu; }
        m->ac = -1;
    }
    if (m->warp) {
        m->warp = 0u;
        R(0x0684) = m->warp_at[0];
        R(0x0685) = m->warp_at[1];
        R(0x0686) = m->warp_at[2];
    }
    if (m->spawn_only >= 0) {
        uint8_t st = R(0x51), n, i;
        unsigned p;
#define PRG(a) m->rom.prg[0x3Au * 0x2000u + ((a) - 0x8000u)]  /* (banks $3A/$3B read as the lua reads them) */
        n = PRG(0x80DFu + st);
        p = (unsigned)PRG(0x80BFu + st) | ((unsigned)PRG(0x80CFu + st) << 8);
        for (i = 0u; i < n; ++i) {
            if ((int)i != m->spawn_only && PRG(p + 3u * n + 4u + i) != 0x80u) {
                R(0x0650u + (i >> 3)) |= m->rom.prg[0x3Eu * 0x2000u + 0x1FB1u + (i & 7u)];
            }
        }
#undef PRG
        m->spawn_only = -1;
    }
}

/* ---- the Boss Gauntlet's win flow (ga_flow.h; tools/mm6_knobs.lua's MM6_GA_*) ---------- */

/* With m->ga.on (off: every hook here returns at once), a Robot Master's
 * defeat (stage $51 0-7) goes as MM2's gauntlet: his own death runs (his
 * hit test $31997D finds his energy below 0: the pieces, $3FED3E -- the
 * music off, the burst -- and his slot gone); the room's object ($F946)
 * finds him gone ($F95F) and counts its 240 frames at $F974, where the
 * victory ($DC = $13, the pads held, the walk to the middle, the orbs, the
 * beam out) would follow: there its count is held at 2 or more, and 60
 * frames on (with free slots enough) the tier's drops are the game's own
 * items (far $41's slot, bank $3A $81F0, as the explosion's drop makes
 * them: dropped, $03FC = $FF -- they fall), at his height, x -/+ $18/$38
 * from him, their 240-frame timeout held ($05B1 kept at $F0, at $CD56) --
 * and the exit is out: MM6 has no teleporter object (its castles' are the
 * background's), so it is drawn into OAM past the sprite pass ($CD5C: from
 * $8C, a beam of Mega Man's own tiles, on the floor he stood on as the bar
 * filled, the far side) and its box tested at $CD56: touched, Mega Man's
 * code is the room's own exit ($389145, as $F9B4 sets it; $06A5 still $80,
 * so straight down to the floor and the beam out, $DFB9), and $F0 = 1
 * there ends the stage as a win does (mega_result WON). */

static const uint8_t k_ga_item[4] = { 0x39u, 0x38u, 0x4Au, 0x49u };   /* 0x76-0x79: big/small energy, weapon's */

static int ga_rm(const Mm6Machine *m) { return m->ga.on && m->ram[0x51] < 8u; }

/* $3FED3E (the pieces; X the slot): his death (slot 8) -- the flow's
 * BEATEN, and a test's energy (ga.hurt). */
void mm6_ga_beaten(Mm6Machine *m, uint8_t x)
{
    if (!ga_rm(m) || x != 8u || m->ga.state != GA_FLOW_FIGHT) { return; }
    m->ga.state = GA_FLOW_BEATEN;
    if (m->ga.hurt >= 1u && m->ga.hurt <= 28u) { R(0x03E5) = (uint8_t)(m->ga.hurt - 1u); }
}

/* Far $41 (bank $3A $81F0): slot x a new object of type y (its tables read
 * from the bank, as there). */
static void ga_spawn(Mm6Machine *m, uint8_t x, uint8_t y)
{
#define P3A(a) m->rom.prg[0x3Au * 0x2000u + ((a) - 0x8000u)]
    R(0x03A0u + x) = y;
    R(0x042Au + x) = P3A(0x82C9u + y);
    R(0x0413u + x) = P3A(0x83C9u + y);
    R(0x0441u + x) = P3A(0x84C9u + y);
    R(0x0458u + x) = P3A(0x85C9u + (y >> 4));
#undef P3A
    R(0x03B7u + x) = 1u;
    R(0x05DFu + x) = 0u;
    R(0x05F6u + x) = 0u;
    R(0x060Du + x) = 0u;
    R(0x0624u + x) = 0u;
    R(0x0583u + x) = 0u;
    R(0x056Cu + x) = 0u;
    R(0x04B4u + x) = 0u;
}

/* $3FF974 (the room's object, X its slot, before its DEC $05B1,X): the
 * count held; 60 frames on, the drops and the exit. */
void mm6_ga_room(Mm6Machine *m, uint8_t x)
{
    uint8_t i, y, n, px, py, sx;
    if (!ga_rm(m) || m->ga.state < GA_FLOW_BEATEN) { return; }
    if (m->ga.state == GA_FLOW_BEATEN && R(0x05B1u + x) <= 0xB4u) {
        for (n = 0u, y = 0x15u; y >= 9u; --y) {
            if (R(0x03A0u + y) == 0u) { ++n; }
        }
        if (n >= m->ga.ndrops) {
            px = R(0x0486);
            sx = (uint8_t)(px - R(0x56));
            py = R(0x04CB) < 0x38u ? 0x38u : R(0x04CB);
            for (i = 0u; i < m->ga.ndrops && i < 2u; ++i) {
                uint8_t k = (uint8_t)(m->ga.drops[i] - GA_FLOW_BIG_HEALTH), off = (uint8_t)(0x18u + i * 0x20u);
                if (k > 3u) { continue; }
                for (y = 0x15u; y >= 9u && R(0x03A0u + y) != 0u; --y) { }   /* ($E5A0's search; not slot 8: his bar's) */
                if (y < 9u) { break; }
                ga_spawn(m, y, k_ga_item[k]);
                R(0x0486u + y) = sx > (uint8_t)(0x20u + off) ? (uint8_t)(px - off) : (uint8_t)(px + off);
                R(0x046Fu + y) = R(0x046F);
                R(0x049Du + y) = 0u;
                R(0x04CBu + y) = py;
                R(0x04E2u + y) = 0u;
                R(0x03FCu + y) = 0xFFu;                /* dropped (the explosion's): it falls */
                m->ga_slot[m->ga.spawned] = y;
                m->ga_type[m->ga.spawned] = k_ga_item[k];
                ++m->ga.spawned;
            }
            m->ga.state = GA_FLOW_DROPS;
            m->ga.exit_x = sx < 0x80u ? 0xD8u : 0x28u; /* the far side */
            m->ga.exit_y = m->ga_floor;
            m->ga.exit_kind = 1u;
            m->ga.state = GA_FLOW_EXIT;
        }
    }
    if (R(0x05B1u + x) < 2u) { R(0x05B1u + x) = 2u; }
}

/* $CD56 (the stage loop, past the spawner; the boss-room knob's place):
 * the floor as his bar fills, the kill harness (n frames after: $03ED = 0
 * and a hit $11 for his own test, $31997D, until he is dead), the drops'
 * timeout held, and the exit's box (touched: Mega Man's code $389145). */
static void ga_cd56(Mm6Machine *m)
{
    uint8_t i;
    if (!ga_rm(m)) { return; }
    if (m->ga.state == GA_FLOW_FIGHT) {
        int full = R(0x0642) == 1u && R(0x03ED) == 0x1Bu;
        if (full && m->ga_floor == 0u) { m->ga_floor = R(0x04CB); }
        if ((m->ga_kill > 0 || m->kill_boss) && m->ga_kill_count >= 0) {
            if (m->ga_kill_count > 0 || full) { ++m->ga_kill_count; }
            if (m->ga_kill_count >= (m->ga_kill > 0 ? m->ga_kill : 60) && R(0x03A8) != 0u && R(0x03ED) < 0x80u) {
                R(0x03ED) = 0u;
                R(0x0574) = 0x11u;
            }
        }
    }
    for (i = 0u; i < m->ga.spawned && i < 2u; ++i) {
        uint8_t s = m->ga_slot[i];
        if (R(0x03A0u + s) == m->ga_type[i] && (R(0x03FCu + s) & 0x80u) && R(0x056Cu + s) == 0u && R(0x05B1u + s) != 0u) {
            R(0x05B1u + s) = 0xF0u;
        }
    }
    if (m->ga.state == GA_FLOW_EXIT && R(0x03E5) < 0x80u) {
        uint8_t mx = (uint8_t)(R(0x0486) - R(0x56)), my = R(0x04CB);
        uint8_t dx = mx > m->ga.exit_x ? (uint8_t)(mx - m->ga.exit_x) : (uint8_t)(m->ga.exit_x - mx);
        if (dx < 0x0Cu && my <= (uint8_t)(m->ga.exit_y + 4u) && (uint8_t)(my + 0x20u) >= m->ga.exit_y) {
            m->ga.state = GA_FLOW_TAKEN;
            m->won_hp = (uint8_t)(R(0x03E5) + 1u);
            R(0x042A) = 0x45u;                         /* ($F9B4's) */
            R(0x0413) = 0x91u;
        }
    }
}

/* $CD5C (past the sprites and the bars, $8C the next free OAM entry): the
 * exit drawn, 2 x 4 sprites of GA_EXIT_TILE on the floor. */
#define GA_EXIT_TILE 0x32u                            /* his beam-in's (palette 0), as the ROM draws it */
static void ga_draw(Mm6Machine *m)
{
    uint8_t r, c;
    if (!ga_rm(m) || m->ga.state != GA_FLOW_EXIT) { return; }
    for (r = 0u; r < 4u; ++r) {
        for (c = 0u; c < 2u; ++c) {
            uint8_t o = R(0x8C);
            if (o == 0u || (o & 1u)) { return; }
            R(0x0200u + o) = (uint8_t)(m->ga.exit_y - 0x15u + r * 8u);
            R(0x0201u + o) = GA_EXIT_TILE;
            R(0x0202u + o) = c ? 0x00u : 0x40u;
            R(0x0203u + o) = (uint8_t)(m->ga.exit_x - 8u + c * 8u);
            R(0x8C) = (uint8_t)(o + 4u);
        }
    }
}

/* The flow's view, each frame (no RAM written). */
static void ga_frame(Mm6Machine *m)
{
    unsigned i;
    if (!m->ga.on) { return; }
    m->ga.px = (uint8_t)(R(0x0486) - R(0x56));
    m->ga.py = R(0x04CB);
    for (i = 0u; i < 2u; ++i) {
        uint8_t s = m->ga_slot[i];
        m->ga.drop_live[i] = (uint8_t)(i < m->ga.spawned && R(0x03A0u + s) == m->ga_type[i]);
        if (m->ga.drop_live[i]) {
            m->ga.drop_x[i] = (uint8_t)(R(0x0486u + s) - R(0x56));
            m->ga.drop_y[i] = R(0x04CBu + s);
        }
    }
    if (m->ga.state >= GA_FLOW_BEATEN && m->ga.state < GA_FLOW_TAKEN && m->ga.seq_frames != 0xFFu &&
        ((R(0x03B6) == 0x80u && R(0x0429) == 0xF9u && R(0x0440) >= 0x8Au) ||   /* the room's victory ($F98A on) */
         R(0x0413) == 0x91u || R(0x0413) == 0x92u)) {                     /* ... Mega Man away */
        ++m->ga.seq_frames;
    }
}

int mm6_stage_main(Mm6Machine *m, Mm6Regs *r)
{
restart:                                              /* $CD49 */
    J(stage_reset(m, r));
    knobs(m);
    for (;;) {
        /* $CD4C */
        J(stage_begin(m, r));
        if (m->boss_step == 2u) {                     /* (the Boss Gauntlet's, $CD4F: his energy) */
            m->boss_step = 0u;
            if (R(0x51) < 8u) {
                if (m->start_hp) { R(0x03E5) = (uint8_t)(m->start_hp - 1u); }
                if (k_boss_room_pal[R(0x51)] != 0u) { boss_room_pal(m, k_boss_room_pal[R(0x51)]); }
                m->boss_step = 3u;
            }
        }
        J(mm6_fade_in(m));
        if (m->kill_boss) { m->kill_boss = 1; }       /* (the test's count, from the stage's start) */
        for (;;) {
            /* $CD52 */
            if (m->faults) { return -1; }
            mm6_far(m, 0xCD52u, r);
            if (m->faults) { return -1; }
            if (m->boss_step >= 3u && ++m->boss_step > 4u) {   /* (the Boss Gauntlet's, $CD56: the second pass, */
                m->boss_step = 0u;                    /*  the beam placed: at the room's door) */
                R(0x0486) = 0x11u;
                R(0x9F) = 0x11u;
            }
            ga_cd56(m);                               /* the win flow's, there (off: nothing) */
            J(mm6_run_objects(m, r));
            if (m->faults) { return -1; }
            J(frame_sprites(m, r));
            ga_draw(m);                               /* the win flow's exit, at $CD5C (off: nothing) */
            mm6_far(m, 0xCD5Cu, r);
            mm6_lag(m);                               /* a lag with rendering on, not placed: here */
            J(mm6_wait1(m));
            if (m->faults) { return -1; }
            ga_frame(m);
            if (m->kill_boss && !m->ga.on && R(0xF0) == 0u && ++m->kill_boss > 241) {   /* (a test's, mm6_mega: the stage won) */
                m->kill_boss = 1;
                if (R(0x51) == 0x0Fu) {               /* (the Capsule's: the ending) */
                    J(mm6_ending(m, r));
                    return -1;
                }
                if (R(0x51) < 8u) { R(0x0692u + RD(0xF6AFu + R(0x51))) |= RD(0xF6B7u + R(0x51)); }   /* ($F4E7's) */
                R(0xF0) = 1u;
            }
            r->a = R(0xF0);
            if (r->a != 0u) { break; }
        }
        /* $CD67: out of the stage */
        R(0xDC) = 0xF0u;
        J(mm6_fade_out(m));
        r->y = 0u;
        R(0xF4) = 0u;
        R(0xF1) = 0u;
        R(0x06A0) = 0u;
        R(0x069C) = 0u;
        R(0x069D) = 0u;
        R(0x57) = 0u;
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        r->a = R(0xF0);
        if (r->a == 3u) {                             /* $CD8A: GAME OVER */
            J(mm6_password_menu(m, r));
            if (m->faults) { return -1; }
            R(0xA9) = 2u;
            r->a = 2u;
            if (R(0x11) == 0u && m->mega) { m->mega_result = MM6_MEGA_QUIT; return 0; }   /* (the Mega Game's select) */
            if (R(0x11) == 0u) { return 0; }
            goto restart;
        }
        if (r->a == 1u) {                             /* $CD9B: the stage won */
            uint8_t a = R(0x51);
            ++R(0x51);
            if (a & RD(0xFF5C)) { return 0; }         /* (BIT: the castles' stages) */
            --R(0x51);
            if (m->mega) { m->mega_result = MM6_MEGA_WON; return 0; }   /* (the Mega Game: his marks made, back) */
            J(mm6_weapon_get(m, r));
            if (m->faults) { return -1; }
            J(mm6_password_menu(m, r));
            if (m->faults) { return -1; }
            r->a = R(0x11);
            if (R(0x11) == 0u) { return 0; }
            goto restart;
        }
        if (r->a != 2u) {                             /* $CDBD: the Wily castle's map (R6), the stage again */
            mm6_far(m, 0xF6CFu, r);
            if (m->faults) { return -1; }
            goto restart;
        }
        /* a death: the stage again from its checkpoint */
    }
}

/* ---- the screen objects (type $80: bank $39 $824D) -------------------------------- */

/* $398416: the checkpoint (screen A, the CHR and palette of the moment)
 * when the camera is on screen A. */
static void checkpoint(Mm6Machine *m, uint8_t a, Mm6Regs *r)
{
    r->a = a;
    if (a != R(0x57)) { return; }
    R(0x0684) = a;
    R(0x0685) = R(0x064F);
    R(0x0686) = R(0x069E);
    r->a = R(0x069E);
}

/* A screen's routine, by JSR $E482 (its address from the script).  1: it
 * yielded (*next); 2: the object gone ($E456). */
static int screen_routine(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    switch (a) {
    case 0x8551:                                      /* Plant's big one: the split, its object ($50) */
        R(0xFB) = 1u;
        R(0x069D) = 0u;
        R(0x05DFu + r->x) = 0u;
        R(0x0677) = 7u;
        R(0x0672) = 0xC1u;
        R(0x069C) = 0xFEu;
        R(0xF4) = 1u;
        r->x = 8u;
        r->y = 0x50u;
        mm6_far(m, 0x8574u, r);
        *next = 0x857Bu;
        return 1;
    case 0x8592:
        checkpoint(m, 9u, r);
        return 0;
    case 0x85A1:                                      /* Plant's: a palette and the CHR ahead; gone ($E456) */
    case 0x85B4:
        J(mm6_palette(m, a == 0x85A1u ? 0x35u : 0x32u, r->x, r->y));
        R(0x064F) = a == 0x85A1u ? 0x93u : 0xBBu;
        J(mm6_chr_queue(m, R(0x064F)));
        return 2;
    case 0x8480:                                      /* the boss doors ($80: the first block) */
    case 0x848E:
        r->y = R(0x51);
        R(0x80) = RD((a == 0x8480u ? 0x9A96u : 0x9AA6u) + r->y);
        mm6_boss_door(m, r);                          /* (JMP $D441) */
        return 0;
    case 0xF946: {                                    /* the boss room */
        uint8_t a_;
        int k = mm6_boss_room(m, r->x, 0xF946u, next, &a_);
        return k == MM6_OBJ_YIELD;
    }
    case 0x86C0:                                      /* Tomahawk Man's: the far background's split */
        if (R(0xF4) != 0u) { r->a = R(0xF4); return 0; }
        R(0x0672) = 0x2Eu;
        R(0x0677) = 0x0Cu;
        R(0xF4) = 1u;
        r->a = 1u;
        return 0;
    case 0x8603:                                      /* thread 2 stopped */
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        r->a = 0u;
        return 0;
    default: {
        int k = mm6_stage_screen(m, a, r, next);      /* R5's stages' */
        if (k >= 0) { return k; }
        mm6_fault(m, 0x390000u | a);
        return 0;
    }
    }
}

static int screen_object(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    uint8_t y, a;
    if (pc >= 0xC000u) { return mm6_boss_room(m, x, pc, next, aout); }   /* its code in the fixed bank */
    r.x = x;
    r.a = 0u;
    r.y = 0u;
    if (pc == 0x824Du) {
        y = R(0x04CBu + x);
        R(0xAA) = RD(0x82EBu + y);
        R(0xAB) = RD(0x836Bu + y);
        R(0x0624u + x) = 1u;
        a = ind(m, 0xAA, 0u);
        R(0x71) = a;
        if (a & 0x80u) {
            R(0x09) = a;
            R(0x08) = ind(m, 0xAA, 1u);
            R(0x71) = ind(m, 0xAA, 2u);
            R(0x0624u + x) = 3u;
            r.y = 3u;
            r.a = 3u;
            {
                int y_;
                m->sp = (uint8_t)(m->sp - 2u);        /* JSR $E482 */
                y_ = screen_routine(m, (uint16_t)(R(0x08) | (R(0x09) << 8)), &r, next);
                m->sp = (uint8_t)(m->sp + 2u);
                if (m->faults) { return MM6_OBJ_DELETE; }
                if (y_ == 2) { *aout = 0xFFu; return MM6_OBJ_DELETE; }
                if (y_) { *aout = (uint8_t)(*next >> 8); return MM6_OBJ_YIELD; }
            }
        }
        x = R(0x8F);
        pc = 0x827Eu;
    }
    for (;;) {
        if (pc == 0x827Eu) {
            y = (uint8_t)(R(0x0624u + x) + 2u);
            R(0xAC) = y;
            for (;;) {
                /* $8286 */
                uint8_t h;
                int taken;
                y = R(0xAC);
                a = ind(m, 0xAA, y);
                m->screen_c = 0u;                     /* (CLC at $8286) */
                if (a == 0u || (a & 0x80u)) { break; }
                h = a;
                R(0x08) = RD(0x9A88u + h);
                R(0x09) = RD(0x9A8Fu + h);
                ++y;
                R(0x73) = ind(m, 0xAA, y);
                ++y;
                a = ind(m, 0xAA, y);
                R(0x72) = a;
                R(0x0687) = a;
                ++y;
                R(0x0697) = R(0x57);
                a = ind(m, 0xAA, y);
                if (a & 0x80u) {
                    R(0x0697) = (uint8_t)(a & 0x7Fu);
                    ++y;
                }
                R(0xAC) = y;
                r.x = h;
                r.y = y;
                J(taken = mm6_exit(m, (uint16_t)(R(0x08) | (R(0x09) << 8)), &r));
                m->screen_c = (uint8_t)(taken != 0);
                if (m->faults) { return MM6_OBJ_DELETE; }
                if (taken) { break; }
            }
            /* $82BE */
            x = R(0x8F);
            y = R(0x0624u + x);
            a = ind(m, 0xAA, y);
            if (a != 0u) {
                R(0x09) = a;
                R(0x08) = ind(m, 0xAA, (uint8_t)(y + 1u));
                int y_;
                r.x = x;
                J(y_ = screen_routine(m, (uint16_t)(R(0x08) | (R(0x09) << 8)), &r, next));
                if (m->faults) { return MM6_OBJ_DELETE; }
                if (y_ == 2) { *aout = 0xFFu; return MM6_OBJ_DELETE; }
                if (y_) { *aout = (uint8_t)(*next >> 8); return MM6_OBJ_YIELD; }   /* (R5: $398611's yields) */
            }
            *next = 0x82D5u;                          /* JSR $E468 at $82D2 */
            *aout = 0x82u;
            return MM6_OBJ_YIELD;
        }
        if (pc == 0x857Bu) {                          /* Plant's big one: until its mouth is gone */
            if (R(0x03AA) != 0u) { *next = 0x857Bu; *aout = 0x85u; return MM6_OBJ_YIELD; }
            R(0x069E) = 0x32u;
            r.y = (uint8_t)(R(0x0441u + x) + 1u);         /* (Y as the object resumed: its bank + 1) */
            J(mm6_palette(m, 0x32u, x, r.y));
            R(0x069C) = 0u;
            R(0xF4) = 0u;
            x = R(0x8F);
            pc = 0x827Eu;
            continue;
        }
        if (pc == 0x82D5u) {
            if (!mm6_offscreen(m, x, &a)) { pc = 0x827Eu; continue; }
            R(0x0682) = 0u;
            R(0x71) = R(0x04CA) != 0u ? 0u : 3u;
            *aout = 0xFFu;
            return MM6_OBJ_DELETE;
        }
        {
            int k = mm6_stage_resume(m, x, pc, next);   /* R5's stages' */
            if (k == 0) { pc = *next; continue; }
            if (k == 1) { *aout = (uint8_t)(*next >> 8); return MM6_OBJ_YIELD; }
            if (k == 2) { *aout = 0xFFu; return MM6_OBJ_DELETE; }
        }
        mm6_fault(m, 0x390000u | pc);
        return MM6_OBJ_DELETE;
    }
}

/* ---- the objects' code ---------------------------------------------------------- */

int mm6_object_code(Mm6Machine *m, uint8_t x, uint32_t pc, uint16_t *next, uint8_t *a)
{
    int k;
    if (((pc >> 16) == 0x39u && R(0x03A0u + x) == 0x80u) || (R(0x03A0u + x) == 0x80u && (uint16_t)pc >= 0xC000u)) {
        return screen_object(m, x, (uint16_t)pc, next, a);   /* (R6: bank $39 has the castle bosses too) */
    }
    k = mm6_player_code(m, x, pc, next, a);
    if (k != MM6_OBJ_NONE) { return k; }
    k = mm6_enemy_code(m, x, pc, next, a);
    if (k != MM6_OBJ_NONE) { return k; }
    mm6_fault(m, pc);
    return MM6_OBJ_DELETE;
}
