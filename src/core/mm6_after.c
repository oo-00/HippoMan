/* mm6_after.c -- Mega Man 6 after a stage: the weapon's screen (bank $3B
 * $BD1B, far $4A), the password and its menu ($F2B4; bank $3C $801D, far
 * $02).  See mm6_after.h.  Registers are followed where the ROM lets them
 * leak into RAM (the far calls' $15/$16/$02). */
#include "core/mm6_after.h"

#include "core/mm6_game.h"
#include "core/mm6_objects.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define WR(a, v)  mm6_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]
#define J(call)   MM6_JSR(m, call)

/* ---- the machine's routines with their registers ----------------------------- */

static void w_wait(Mm6Machine *m, Mm6Regs *r, uint8_t n)    /* $C5F6 */
{
    J(mm6_wait(m, n));
    r->a = n;
}

static void w_wait1(Mm6Machine *m)                          /* $C62B */
{
    J(mm6_wait1(m));
}

static void w_pal(Mm6Machine *m, Mm6Regs *r, uint8_t a)     /* $C9EF */
{
    J(mm6_palette(m, a, r->x, r->y));
    r->a = a;
}

static void w_chr(Mm6Machine *m, Mm6Regs *r, uint8_t a)     /* $CAA4 */
{
    int direct = R(0xFD) == 0u;
    J(mm6_chr(m, a, r->x));
    r->a = a;
    if (direct) { r->y = 0x10u; }
}

static void w_clear(Mm6Machine *m, Mm6Regs *r)              /* $C9BF */
{
    r->a = R(0xFD);
    J(mm6_nt_clear(m));
    r->x = 0u;
    r->y = 0u;
}

static void w_sprites(Mm6Machine *m, Mm6Regs *r)            /* $E1DD */
{
    J(mm6_draw_sprites(m, r));
}

static void w_anim(Mm6Machine *m, Mm6Regs *r, uint8_t y)    /* $E522: slot X */
{
    J(mm6_anim_set(m, r->x, y));
    r->a = 1u;
    r->y = 0u;
}

/* $E5AB: a free slot from 21 down to 8 ($E59B) made an object of type Y
 * (far $41 at $E5B0).  None: X = 7 (the carry set). */
static void spawn_free(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = 0x15u;
    for (;;) {
        r->a = R(0x03A0u + x);
        if (r->a == 0u) { break; }
        --x;
        if (x < 8u) { r->x = x; return; }
    }
    r->x = x;
    mm6_far(m, 0xE5B0u, r);
}

/* ---- the password's dots ($F473) --------------------------------------------- */

/* $F3B7: cell Y as row $05C8, column $05B1 (A). */
static void cell_rc(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a = r->y;
    R(0x05C8) = 0u;
    while (a >= 6u) {
        ++R(0x05C8);
        a = (uint8_t)(a - 6u);
        if (a == 0u) { break; }
    }
    R(0x05B1) = a;
    r->a = a;
}

/* $F473: the password of $0692-$0695 in dots on the grid: the key (one of
 * the four corners: $F3 bit 1 | $0696) and, for each byte X (3 down to
 * 0), the cell whose number ($0C: $F58F + key's) is X and whose value ($0E:
 * $F61F + key's) is the byte, searched from $23 down. */
static void dots(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t k, y, x;
    unsigned s, p0c, p0e;
    int guard = 0;
    k = (uint8_t)((R(0xF3) & 2u) | R(0x0696));
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    y = k;
    r->a = RD(0xF57Fu + y);
    s = (unsigned)r->a + 0x8Fu;
    R(0x0C) = (uint8_t)s;
    R(0x0D) = (uint8_t)(0xF5u + (s >> 8));
    s = (unsigned)r->a + 0x1Fu;
    R(0x0E) = (uint8_t)s;
    R(0x0F) = (uint8_t)(0xF6u + (s >> 8));
    r->a = R(0x0F);
    r->y = 1u;
    J(spawn_free(m, r));
    w_anim(m, r, 0x9Du);
    m->sp = (uint8_t)(m->sp + 1u);                    /* PLA TAY */
    y = k;
    R(0x0486u + r->x) = RD(0xF587u + y);
    R(0x04CBu + r->x) = RD(0xF58Bu + y);
    p0c = (unsigned)R(0x0C) | ((unsigned)R(0x0D) << 8);
    p0e = (unsigned)R(0x0E) | ((unsigned)R(0x0F) << 8);
    x = 3u;
    for (;;) {
        /* $F4B1 */
        y = 0x24u;
        for (;;) {
            do {
                --y;
                if (++guard > 0x4000) { mm6_fault(m, 0x3FF4B4u); return; }
            } while (RD(p0c + y) != x);
            if (R(0x0692u + x) == RD(p0e + y)) { break; }
        }
        r->x = x;
        r->y = y;
        J(cell_rc(m, r));
        m->sp = (uint8_t)(m->sp - 1u);                /* TXA PHA */
        r->y = 1u;
        J(spawn_free(m, r));
        w_anim(m, r, 0x9Du);
        r->y = R(0x05B1);
        R(0x0486u + r->x) = RD(0xF563u + r->y);
        r->y = R(0x05C8);
        r->a = RD(0xF569u + r->y);
        R(0x04CBu + r->x) = r->a;
        m->sp = (uint8_t)(m->sp + 1u);                /* PLA TAX */
        r->a = x;
        if ((int8_t)--x < 0) { break; }
    }
    r->x = x;
}

/* ---- the menu (bank $3C $801D, far $02) --------------------------------------- */

/* $801D: ($A9 negative: the Robot Masters' marks, far $4B, and the
 * password's text $18 for 255 frames) the password shown with its text
 * $17 and the cursor (slot 0); then CONTINUE / STAGE SELECT (text $19:
 * Up/Down, A or Start) -- $11 = 0 or 1 -- or, in the castles ($51 bit 3),
 * text $1A and a button ($11 = 1). */
static void menu(Mm6Machine *m, Mm6Regs *r)
{
    R(0xDC) = 0x15u;
    r->a = R(0xA9);
    if (r->a & 0x80u) {
        mm6_far(m, 0x8025u, r);
        R(0xDC) = 0x14u;
        r->a = 0x18u;
        mm6_far(m, 0x802Fu, r);
        r->a = 0u;
        R(0x05B1) = 0u;
        while (--R(0x05B1) != 0u) { w_wait1(m); }
        R(0xDC) = 0x15u;
    }
    /* $8047 */
    r->a = 0x17u;
    mm6_far(m, 0x8049u, r);
    r->x = 0u;
    r->y = 0x10u;
    mm6_far(m, 0x8051u, r);
    w_anim(m, r, 0x9Bu);
    R(0x0486) = 0x50u;
    r->a = (uint8_t)(R(0x51) & 8u);
    if (r->a == 0u) {
        r->a = 0x19u;
        mm6_far(m, 0x8067u, r);
        r->a = 0u;
        R(0x05B1) = 0u;
        for (;;) {
            /* $8070 */
            r->y = R(0x05B1);
            r->a = RD(0x80A6u + r->y);
            R(0x04CB) = r->a;
            w_sprites(m, r);
            for (;;) {
                w_wait1(m);
                if (R(0x42) & 0x90u) { goto chosen; }
                if (R(0x42) & 0x0Cu) { break; }
            }
            R(0xDC) = 0x32u;
            R(0x05B1) ^= 1u;
        }
chosen:
        r->a = R(0x05B1);
        R(0x11) = r->a;
    } else {
        /* $80A8 */
        R(0x04CB) = 0xC3u;
        r->a = 0x1Au;
        mm6_far(m, 0x80AFu, r);
        w_sprites(m, r);
        do { w_wait1(m); } while (!(R(0x42) & 0x90u));
        R(0x11) = 1u;
    }
    /* $809E */
    r->a = 0x33u;
    R(0xDC) = 0x33u;
    J(mm6_fade_out(m));
}

void mm6_password_menu(Mm6Machine *m, Mm6Regs *r)
{
    J((mm6_far(m, 0xF2ABu, r), mm6_far(m, 0xF2AFu, r)));   /* $F2AB: the objects reset, the grid */
    if (!m->mega) { J(dots(m, r)); }                  /* (the Mega Game has no passwords) */
    w_sprites(m, r);
    mm6_far(m, 0xF2BDu, r);
}

/* ---- the Robot Masters' marks from $BA45 (far $4B) ------------------------------ */

static void marks(Mm6Machine *m, Mm6Regs *r)
{
    int y;
    uint8_t x = r->x, a;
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

/* ---- the weapon's screen (bank $3B $BD1B, far $4A) ------------------------------- */

/* $BF57: A frames of sprites. */
static void frames(Mm6Machine *m, Mm6Regs *r, uint8_t a)
{
    R(0x05C8) = a;
    do {
        w_sprites(m, r);
        w_wait1(m);
    } while (--R(0x05C8) != 0u);
}

/* $BEE6: $0360 = $0380 + $49 (at $3F and up: $30; an $xF colour: $x0),
 * then 5 frames. */
static void flash_step(Mm6Machine *m, Mm6Regs *r)
{
    int x;
    uint8_t a = 0u;
    for (x = 0x1F; x >= 0; --x) {
        a = (uint8_t)(R(0x0380u + (unsigned)x) + R(0x49));
        if (a >= 0x3Fu) { a = 0x30u; }
        R(0x0360u + (unsigned)x) = a;
        a &= 0x0Fu;
        if (a == 0x0Fu) {
            a = (uint8_t)(R(0x0360u + (unsigned)x) & 0xF0u);
            R(0x0360u + (unsigned)x) = a;
        }
    }
    r->x = 0xFFu;
    ++R(0x46);
    w_wait(m, r, 5u);
}

static void keep(Mm6Machine *m, Mm6Regs *r)                  /* $DEA3 */
{
    J(mm6_palette_keep(m));
    r->x = 0xFFu;
    r->a = R(0x0360);
}

static void unkeep(Mm6Machine *m, Mm6Regs *r)                /* $DEAF */
{
    int x;
    for (x = 0x1F; x >= 0; --x) { R(0x0360u + (unsigned)x) = R(0x0380u + (unsigned)x); }
    r->x = 0xFFu;
    r->a = R(0x0380);
    ++R(0x46);
}

/* $BEB2: from white ($49 $40 down to 0) / $BECB: to white ($49 0 up to
 * $40), the palette back after. */
static void flash(Mm6Machine *m, Mm6Regs *r, int up)
{
    J(keep(m, r));
    if (!up) {
        R(0x49) = 0x40u;
        do {
            J(flash_step(m, r));
            r->a = (uint8_t)(R(0x49) - 0x10u);
            R(0x49) = r->a;
        } while (!(r->a & 0x80u));
    } else {
        R(0x49) = 0u;
        do {
            J(flash_step(m, r));
            r->a = (uint8_t)(R(0x49) + 0x10u);
            R(0x49) = r->a;
        } while (r->a != 0x50u);
    }
    J(unkeep(m, r));
    ++R(0x46);
}

/* $BF10: palettes $1B, $17, $07 down four steps, 5 frames each. */
static void fade_three(Mm6Machine *m, Mm6Regs *r)
{
    R(0x05C8) = 4u;
    do {
        J(mm6_fade_sub(m, 0x1Bu));
        J(mm6_fade_sub(m, 0x17u));
        J(mm6_fade_sub(m, 0x07u));
        r->x = 3u;
        r->y = 0xFFu;
        w_wait(m, r, 5u);
    } while (--R(0x05C8) != 0u);
}

/* $BF2F: palettes $17 and $13 up from $0380 ($49 from $40), 5 frames a
 * step. */
static void fade_two(Mm6Machine *m, Mm6Regs *r)
{
    J(keep(m, r));
    R(0x49) = 0x40u;
    R(0x05C8) = 5u;
    do {
        J(mm6_fade_from(m, 0x17u));
        J(mm6_fade_from(m, 0x13u));
        r->x = 0x0Fu;
        r->y = 0xFFu;
        w_wait(m, r, 5u);
        r->a = (uint8_t)(R(0x49) - 0x10u);
        R(0x49) = r->a;
    } while (--R(0x05C8) != 0u);
}

static void weapon_screen(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a, y, st;
    unsigned s;
    r->a = R(0x06A5);
    if (r->a & 0x80u) { return; }
    st = R(0x51);
    r->a = st;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    r->a = 5u;
    J(mm6_stage_load(m, r));                          /* $DBD7: Centaur Man's stage behind */
    R(0x57) = 7u;
    m->sp = (uint8_t)(m->sp + 1u);                    /* PLA */
    r->a = st;
    R(0x51) = st;
    R(0x71) = 0u;
    R(0xDC) = 0x16u;
    w_wait1(m);
    w_clear(m, r);
    mm6_far(m, 0xBD3Du, r);
    r->a = 0x43u;
    mm6_far(m, 0xBD43u, r);
    w_chr(m, r, 0x8Fu);
    w_chr(m, r, 0xC8u);
    w_chr(m, r, 0x6Cu);
    w_pal(m, r, 0xDCu);
    R(0x0678) = 0x50u;
    R(0x0672) = 0x40u;
    R(0x0677) = 0x17u;
    r->a = 1u;
    R(0xF4) = 1u;
    r->y = 0x90u;
    r->x = 8u;
    mm6_far(m, 0xBD72u, r);
    w_anim(m, r, 0x78u);
    r->y = 0u;
    J(mm6_place(m, r->x, 0u));
    r->a = RD(0xE4C2u);
    w_sprites(m, r);
    J(mm6_fade_in(m));
    J(frames(m, r, 0x40u));
    r->y = 0x90u;
    r->x = 9u;
    mm6_far(m, 0xBD8Fu, r);
    w_anim(m, r, 0x79u);
    r->y = 0u;
    J(mm6_place(m, r->x, 0u));
    r->a = 0x65u;
    R(0xDC) = 0x65u;
    J(frames(m, r, 8u));
    r->a = 0u;
    R(0x03A9) = 0u;
    r->x = 8u;
    w_anim(m, r, 0x7Au);
    w_sprites(m, r);
    J(flash(m, r, 1));
    y = R(0x51);
    r->y = y;
    a = RD(0xF700u + y);
    R(0x0699) = a;
    w_pal(m, r, (uint8_t)(a + 0xF7u));
    J(flash(m, r, 0));
    do {
        /* $BDC9 */
        R(0x048E) = (uint8_t)(R(0x048E) + 2u);
        w_sprites(m, r);
        w_wait1(m);
        R(0x0678) = (uint8_t)(R(0x0678) - 2u);
    } while (R(0x0678) != 0u);
    R(0xF4) = 0u;
    R(0x069F) = 1u;
    R(0x06A6) = 0x37u;
    R(0x06AC) = 4u;
    s = (unsigned)R(0x51) + 0x60u;
    s = (s & 0xFFu) + R(0x06A5) + (s >> 8);
    r->a = (uint8_t)s;
    mm6_far(m, 0xBDF8u, r);                           /* the weapon's text, typed */
    R(0x06AC) = 2u;
    r->a = 0u;
    R(0x069F) = 0u;
    w_wait(m, r, 0x5Au);
    J(fade_three(m, r));
    r->a = 0x47u;
    mm6_far(m, 0xBE10u, r);
    r->a = 0u;
    R(0x03A8) = 0u;
    w_sprites(m, r);
    w_chr(m, r, 0x00u);
    w_chr(m, r, 0x01u);
    w_pal(m, r, 0x09u);
    w_pal(m, r, (uint8_t)(R(0x0699) + 0xAFu));
    y = R(0x0699);
    r->y = y;
    R(0x0688u + y) = 0x1Bu;
    w_chr(m, r, RD(0xF708u + y));
    r->x = 0u;
    R(0x98) = 0u;
    r->y = 4u;
    mm6_far(m, 0xBE48u, r);                           /* Mega Man (type 4) into slot 0 */
    R(0x0486) = 0xA0u;
    R(0x04CB) = 0x74u;
    r->a = 7u;
    R(0x046F) = 7u;
    w_wait(m, r, 0x1Eu);
    r->a = 0u;
    R(0x40) = 0u;
    R(0x42) = 0u;
    J(mm6_run_objects(m, r));
    w_sprites(m, r);
    J(fade_two(m, r));
    w_wait(m, r, 0x0Au);
    R(0x05B9) = 0xF0u;
    do {
        /* $BE79: B pressed every 64 frames (the weapon shown) */
        r->y = 0u;
        r->x = R(0x51);
        if (((R(0x05B9) + RD(0xBEAAu + r->x)) & 0x3Fu) == 0u) { r->y = 0x40u; }
        R(0x40) = r->y;
        R(0x42) = r->y;
        J(mm6_run_objects(m, r));
        w_sprites(m, r);
        w_wait1(m);
    } while (--R(0x05B9) != 0u);
    r->a = 0u;
    R(0x03A0) = 0u;
    w_wait(m, r, 0x5Au);
    J(mm6_fade_out(m));
}

void mm6_weapon_get(Mm6Machine *m, Mm6Regs *r)
{
    mm6_far(m, 0xF6FBu, r);
}

/* ---- far routines ------------------------------------------------------------- */

int mm6_after_far(Mm6Machine *m, uint32_t target, Mm6Regs *r)
{
    switch (target) {
    case 0x3C801Du: menu(m, r); return 1;
    case 0x3BBA45u: marks(m, r); return 1;
    case 0x3BBD1Bu: weapon_screen(m, r); return 1;
    default: return 0;
    }
}
