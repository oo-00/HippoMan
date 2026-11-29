/* mm6_front.c -- Mega Man 6's front end, transcribed: thread 0 from $CCB1
 * (the fixed bank), the text writer and the Robot Master's show (bank
 * $3C), the intro's script (bank $3D), the stage select ($F05E).  See
 * mm6_front.h.  Registers are followed where the ROM lets them leak into
 * RAM (Mm6Regs). */
#include "core/mm6_front.h"

#include "core/mm6_after.h"
#include "core/mm6_castle.h"
#include "core/mm6_game.h"
#include "core/mm6_objects.h"
#include "core/mm6_player.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define WR(a, v)  mm6_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]
#define J(call)   MM6_JSR(m, call)

/* Pad bits as MM6 keeps them ($40 held, $42 new): A $80, B $40, Select
 * $20, Start $10, Up $08, Down $04, Left $02, Right $01. */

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

static void w_far(Mm6Machine *m, Mm6Regs *r, uint16_t site)
{
    mm6_far(m, site, r);
}

/* ---- the text writer (bank $3C $8631) ---------------------------------------- */

/* $8723: the queue typed out a letter at a time ($06AC frames each, the
 * sound $06A6): each entry sent as entries of one letter. */
static void type_out(Mm6Machine *m)
{
    uint8_t x = R(0x47);
    if (x != 0u) {
        R(0x00) = x;
        x = 4u;
        for (;;) {
            R(0x01) = R(0x0780);
            do {
                uint8_t v;
                R(0x0780) = 1u;
                R(0x47) = 4u;
                if (R(0x06A6) != 0u) { R(0xDC) = R(0x06A6); }
                J(mm6_wait(m, R(0x06AC)));
                R(0x0783) = R(0x0780u + x);
                ++x;
                v = (uint8_t)(R(0x0782) + 1u);
                R(0x0782) = v;
                R(0x0781) = (uint8_t)(R(0x0781) + (v == 0u));
            } while (--R(0x01) != 0u);
            R(0x0780) = R(0x0783);
            R(0x0781) = R(0x0780u + x);
            ++x;
            R(0x0782) = R(0x0780u + x);
            ++x;
            R(0x0783) = R(0x0780u + x);
            ++x;
            if (x >= R(0x00)) { break; }
        }
    }
    R(0x06A6) = 0u;
}

/* $8631: text A ($8787/$882F) into the queue at $0780 ($47): entries of a
 * count byte ($40: at the address running on in $0A/$0B; $80: a run of
 * one tile counting up), an address (a byte with $40 set: an offset from
 * the last; else the high byte, $F1 added, and the low byte), and the
 * tiles (the address byte's $80: one tile repeated).  The queue goes to
 * the PPU when $30 long (straight, rendering off; else the NMI's, a frame
 * waited).  Returns A = Y, X = the text. */
static void text(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->a, y, a;
    unsigned p;
    R(0x03) = x;
    m->sp = (uint8_t)(m->sp - 1u);                    /* TYA PHA */
    R(0x93) = RD(0x882Fu + x);
    R(0x92) = RD(0x8787u + x);
    y = 0u;
    for (;;) {
        unsigned s;
        mm6_lag(m);
        x = R(0x47);
        R(0x00) = y;
        s = (unsigned)R(0x92) + R(0x00);
        R(0x92) = (uint8_t)s;
        R(0x93) = (uint8_t)(R(0x93) + (s >> 8));
        p = (unsigned)R(0x92) | ((unsigned)R(0x93) << 8);
        y = 0u;
        a = RD(p);
        if (a == 0u) { break; }
        y = 1u;
        R(0x01) = a;
        R(0x0780u + x) = (uint8_t)(a & 0x3Fu);
        ++x;
        if (R(0x01) & 0x40u) {                         /* at the running address */
            R(0x0780u + x) = R(0x0B);
            R(0x02) = R(0x0B);
            ++x;
            R(0x0780u + x) = R(0x0A);
            ++x;
        } else {
            a = RD(p + y);
            ++y;
            R(0x02) = a;
            if (a & 0x40u) {                           /* an offset from it */
                s = (unsigned)(a & 0x3Fu) + R(0x0A);
                R(0x0A) = (uint8_t)s;
                R(0x0B) = (uint8_t)(R(0x0B) + (s >> 8));
                R(0x0780u + x) = R(0x0B);
                ++x;
                R(0x0780u + x) = R(0x0A);
                ++x;
            } else {
                R(0x0B) = (uint8_t)((a & 0x3Fu) | R(0xF1));
                R(0x0780u + x) = R(0x0B);
                ++x;
                a = RD(p + y);
                ++y;
                R(0x0A) = a;
                R(0x0780u + x) = a;
                ++x;
            }
        }
        /* $86AF */
        s = (unsigned)(R(0x01) & 0x3Fu) + R(0x0A);
        R(0x0A) = (uint8_t)s;
        R(0x0B) = (uint8_t)(R(0x0B) + (s >> 8));
        if (R(0x01) & 0x80u) {                         /* a run counting up */
            unsigned c = 0u;
            R(0x01) = (uint8_t)(R(0x01) & 0x3Fu);
            a = RD(p + y);
            ++y;
            do {
                R(0x0780u + x) = a;
                ++x;
                s = (unsigned)a + 1u + c;
                a = (uint8_t)s;
                c = s >> 8;
            } while (--R(0x01) != 0u);
        } else {
            R(0x01) = (uint8_t)(R(0x01) & 0x3Fu);
            if (R(0x02) & 0x80u) {                     /* one tile repeated */
                a = RD(p + y);
                ++y;
                do {
                    R(0x0780u + x) = a;
                    ++x;
                } while (--R(0x01) != 0u);
            } else {
                do {
                    R(0x0780u + x) = RD(p + y);
                    ++y;
                    ++x;
                } while (--R(0x01) != 0u);
            }
        }
        /* $86FC */
        R(0x47) = x;
        if (x >= 0x30u) {
            if (R(0xFD) == 0u) {
                R(0x00) = y;
                J(mm6_ppu_queue(m));
                WR(0x2000, R(0xFC));
                y = R(0x00);
            } else {
                if (R(0x069F) != 0u) { J(type_out(m)); }
                J(mm6_wait1(m));
            }
        }
    }
    /* $8616 */
    R(0x47) = x;
    if (R(0x069F) != 0u) { J(type_out(m)); }
    while (R(0x47) >= 0x31u) { J(mm6_wait1(m)); }
    r->x = R(0x03);
    m->sp = (uint8_t)(m->sp + 1u);
    r->a = r->y;
}

/* ---- the object lists ($F254/$F258) ------------------------------------------ */

/* Objects of type $07 into the free slots from 22 down: X, Y and an
 * animation each from ($0C), to a 0. */
void mm6_spawn_list(Mm6Machine *m, Mm6Regs *r, uint8_t type, uint16_t site)
{
    unsigned p = (unsigned)R(0x0C) | ((unsigned)R(0x0D) << 8);
    uint8_t x, y;
    R(0x07) = type;
    x = 0x16u;
    y = 0u;
    R(0x06) = y;
    for (;;) {
        if (R(0x03A0u + x) == 0u) {
            y = R(0x06);
            r->a = RD(p + y);
            if (r->a == 0u) { break; }
            r->x = x;
            r->y = R(0x07);
            w_far(m, r, site);
            y = R(0x06);
            R(0x0486u + x) = RD(p + y);
            ++y;
            R(0x04CBu + x) = RD(p + y);
            ++y;
            r->a = RD(p + y);
            ++y;
            R(0x06) = y;
            y = r->a;
            J(mm6_anim_set(m, x, y));
            r->a = 1u;
            y = 0u;
        }
        if ((int8_t)--x < 0) { break; }
    }
    r->x = x;
    r->y = y;
}

/* ---- the intro (bank $3D $BD00: a script of commands at $BD7C) ------------------ */

/* $BE41: A frames, or out of the intro at once on a button (faded, the
 * music stopped: the stack back to $90).  Returns 1 for that. */
static int intro_wait(Mm6Machine *m, uint8_t a)
{
    R(0x05C8) = a;
    for (;;) {
        w_wait1(m);
        if (R(0x40) != 0u) {
            J(mm6_fade_out(m));
            R(0xDC) = 0xF0u;
            return 1;
        }
        if (--R(0x05C8) == 0u) { return 0; }
    }
}

/* $BF05/$BF38: palettes X-3..X (X = $05DF) faded in from $0380 ($49 from
 * $30, $060D frames a step) / out. */
static void intro_fade_in(Mm6Machine *m, Mm6Regs *r)
{
    R(0x060D) = 5u;
    R(0x49) = 0x30u;
    R(0x05B1) = 4u;
    do {
        r->x = R(0x05DF);
        J(mm6_fade_from(m, r->x));
        r->x = (uint8_t)(r->x - 4u);
        r->y = 0xFFu;
        w_wait(m, r, R(0x060D));
        R(0x49) = (uint8_t)(R(0x49) - 0x10u);
    } while (--R(0x05B1) != 0u);
}

static void intro_fade_out(Mm6Machine *m, Mm6Regs *r)
{
    R(0x05B1) = 4u;
    do {
        r->x = R(0x05DF);
        J(mm6_fade_sub(m, r->x));
        r->x = (uint8_t)(r->x - 4u);
        r->y = 0xFFu;
        w_wait(m, r, 5u);
    } while (--R(0x05B1) != 0u);
}

/* Command X with argument A ($BD5E/$BD6D), reached by JMP ($0008): the
 * routine runs at this level.  Returns 1: out of the intro. */
static int intro_command(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t cmd = r->x;
    switch (cmd) {
    case 0x0:                                         /* $C9BF */
        r->a = R(0xFD);
        mm6_nt_clear(m);
        r->x = 0u;
        r->y = 0u;
        break;
    case 0x1:                                         /* $C9EF */
        mm6_palette(m, r->a, r->x, r->y);
        break;
    case 0x2:                                         /* $8631 */
        text(m, r);
        break;
    case 0x3: {                                       /* $CAA4 */
        int direct = R(0xFD) == 0u;
        mm6_chr(m, r->a, r->x);
        if (direct) { r->y = 0x10u; }
        break;
    }
    case 0x4:                                         /* $CA89 */
        mm6_fade_in(m);
        break;
    case 0x5:                                         /* $BE41 */
        if (intro_wait(m, r->a)) { return 1; }
        break;
    case 0x6:                                         /* $BE39 */
        J(mm6_fade_out(m));
        w_far(m, r, 0xBE3Cu);
        break;
    case 0x7:                                         /* $DEA3 */
        mm6_palette_keep(m);
        r->x = 0xFFu;
        break;
    case 0x8:                                         /* $BF00 */
    case 0x9:                                         /* $BEF9 */
        R(0x05DF) = cmd == 0x8u ? 3u : 7u;
        intro_fade_in(m, r);
        break;
    case 0xA:                                         /* $BF33 */
    case 0xB:                                         /* $BF2C */
        R(0x05DF) = cmd == 0xAu ? 3u : 7u;
        intro_fade_out(m, r);
        break;
    case 0xC:                                         /* $BE93: robots, and thread 2's colours */
        if (R(0x0624) != 0u) {
            R(0x0C) = 0x7Fu;
            R(0x0D) = 0xBEu;
        } else {
            R(0x0C) = 0x78u;
            R(0x0D) = 0xBEu;
        }
        J(mm6_spawn_list(m, r, 0x90u, 0xF26Fu));
        w_sprites(m, r);
        ++R(0x0624);
        mm6_thread_create(m, 0x16u);                  /* JMP $C5C7 */
        r->x = 0x16u;
        r->y = 2u;
        break;
    case 0xD:                                         /* $BE5C: typed */
        r->y = 1u;
        R(0x069F) = 1u;
        J(text(m, r));
        R(0x069F) = 0u;
        break;
    case 0xE:                                         /* $BE6A */
        R(0x0C) = 0x83u;
        R(0x0D) = 0xBEu;
        J(mm6_spawn_list(m, r, 0x60u, 0xF26Fu));
        mm6_draw_sprites(m, r);                       /* JMP $E1DD */
        break;
    default:
        mm6_fault(m, 0x3DBD5Bu);
        return 1;
    }
    return 0;
}

/* $BD00 (far $01): the intro's script ($BD7C), the objects reset before
 * and after. */
static void intro(Mm6Machine *m, Mm6Regs *r)
{
    R(0x90) = m->sp;
    r->y = 2u;
    mm6_thread_kill(m, 2u);
    r->a = 0u;
    R(0xF7) = 0u;
    R(0xF9) = 0u;
    R(0x069D) = 0u;
    R(0x069C) = 0u;
    R(0xF4) = 0u;
    w_far(m, r, 0xBD16u);
    w_sprites(m, r);
    R(0xDC) = 0x0Du;
    R(0x52) = 0x7Cu;
    R(0x53) = 0xBDu;
    /* $BD31 */
    m->sp = (uint8_t)(m->sp - 2u);
    r->y = 0u;
    R(0x05F6) = 0u;
    R(0x0624) = 0u;
    for (;;) {
        unsigned p = (unsigned)R(0x52) | ((unsigned)R(0x53) << 8);
        uint8_t y = R(0x05F6), a;
        int out;
        mm6_lag(m);
        a = RD(p + y);
        if (a & 0x80u) { r->y = y; r->a = a; break; }
        r->x = a;
        ++y;
        r->a = RD(p + y);
        ++y;
        R(0x05F6) = y;
        r->y = y;
        R(0x08) = RD(0xBD5Eu + r->x);
        R(0x09) = RD(0xBD6Du + r->x);
        J(out = intro_command(m, r));
        if (out) {                                    /* LDX $90, TXS, RTS: out of $BD00 */
            m->sp = R(0x90);
            return;
        }
    }
    m->sp = (uint8_t)(m->sp + 2u);
    w_far(m, r, 0xBD2Cu);
}

/* ---- the Robot Master's show (bank $3C $80C5, far $03) --------------------------- */

static void show_fade(Mm6Machine *m, Mm6Regs *r, int up)   /* $8276 / $82B2 */
{
    uint8_t a;
    if (up) {
        R(0x0370) = R(0x0374) = R(0x0378) = R(0x037C) = 0u;
        do {
            ++R(0x46);
            w_wait(m, r, 4u);
            a = (uint8_t)(R(0x0370) + 0x10u);
            R(0x0370) = R(0x0374) = R(0x0378) = R(0x037C) = a;
        } while (a < 0x4Fu);
        a = 0x30u;
    } else {
        do {
            ++R(0x46);
            w_wait(m, r, 4u);
            a = (uint8_t)(R(0x0370) - 0x10u);
            R(0x0370) = R(0x0374) = R(0x0378) = R(0x037C) = a;
        } while (!(a & 0x80u));
        a = 0x0Fu;
    }
    R(0x0370) = R(0x0374) = R(0x0378) = R(0x037C) = a;
    ++R(0x46);
}

static void boss_show(Mm6Machine *m, Mm6Regs *r)
{
    int x;
    uint8_t y;
    w_chr(m, r, 0x01u);
    w_pal(m, r, 0x39u);
    w_far(m, r, 0x80CFu);
    w_sprites(m, r);
    y = R(0x51);
    r->y = y;
    w_chr(m, r, RD(0xF20Cu + y));
    w_wait(m, r, 0x10u);
    R(0xDC) = 0x10u;
    w_pal(m, r, 0x01u);
    J(mm6_fade_in(m));
    for (x = 0x0F; x >= 0; --x) {                     /* sixteen streaks */
        r->x = (uint8_t)x;
        r->y = 0x4Cu;
        w_far(m, r, 0x80F3u);
    }
    for (x = 0x0F; x >= 0; --x) {
        R(0x04CBu + (unsigned)x) = RD(0x82DEu + (unsigned)x);
        R(0x0486u + (unsigned)x) = RD(0x82FEu + (unsigned)x);
        R(0x03CEu + (unsigned)x) = RD(0x831Eu + (unsigned)x);
        R(0x049Du + (unsigned)x) = RD(0x830Eu + (unsigned)x);
        R(0x04E2u + (unsigned)x) = RD(0x82EEu + (unsigned)x);
    }
    r->x = 0xFFu;
    R(0x07) = 0x1Eu;
    do {
        w_wait1(m);
        J(mm6_run_objects(m, r));
        w_sprites(m, r);
    } while (--R(0x07) != 0u);
    for (x = 0x0F; x != 0; --x) { R(0x03A0u + (unsigned)x) = 0u; }
    R(0x0458) = 0x24u;
    R(0x0486) = 0x80u;
    R(0x04CB) = 0x78u;
    y = RD(0xF1FCu + R(0x51));
    r->x = 0u;
    J(mm6_anim_set(m, 0u, y));
    r->a = 1u;
    r->y = 0u;
    w_sprites(m, r);
    w_pal(m, r, 0x8Au);
    w_wait(m, r, 1u);
    R(0xDC) = 0x61u;
    J(show_fade(m, r, 1));
    R(0xDC) = 0x61u;
    w_wait(m, r, 8u);
    J(show_fade(m, r, 0));
    w_wait(m, r, 1u);
    J(mm6_fade_out(m));
    r->y = R(0x51);
    w_pal(m, r, RD(0xF214u + r->y));
    w_wait(m, r, 1u);
    r->y = RD(0xF204u + R(0x51));
    r->x = 0u;
    J(mm6_anim_set(m, 0u, r->y));
    r->a = 1u;
    r->y = 0u;
    mm6_thread_create(m, 5u);
    mm6_thread_create(m, 8u);
    r->x = 8u;
    r->y = 2u;
    w_pal(m, r, 0x39u);
    r->a = 0x13u;
    w_far(m, r, 0x81A2u);
    w_chr(m, r, 0x8Fu);
    w_sprites(m, r);
    J(mm6_fade_in(m));
    /* $81B1: his stats, a letter at a time */
    y = R(0x51);
    R(0x05B1) = RD(0x8606u + y);
    R(0x05B2) = RD(0x860Eu + y);
    R(0x03CE) = 0u;
    R(0x0624) = 8u;
    R(0x05DF) = 0x20u;
    R(0x05C8) = 0x6Au;
    R(0x060D) = 1u;
    R(0x05F6) = 1u;
    for (;;) {
        uint8_t a;
        R(0x00) = R(0x05B1);
        R(0x01) = R(0x05B2);
        a = RD(((unsigned)R(0x00) | ((unsigned)R(0x01) << 8)) + R(0x03CE));
        if (a & 0x80u) {                              /* a line's end */
            uint8_t k;
            if ((int8_t)--R(0x0624) < 0) { break; }
            k = R(0x0624);
            R(0x05C8) = RD(0x85F6u + k);
            R(0x05DF) = RD(0x85FEu + k);
            R(0x060D) = RD(0x85EEu + k);
            R(0x05F6) = R(0x060D);
            ++R(0x03CE);
            continue;
        }
        if (a != 0u && R(0x0624) == 0u) { R(0xDC) = 0x27u; }
        {
            uint8_t q = R(0x47);
            R(0x0783u + q) = a;
            R(0x0780u + q) = 1u;
            R(0x0781u + q) = R(0x05DF);
            R(0x0782u + q) = R(0x05C8);
            ++R(0x05C8);
            R(0x47) = (uint8_t)(q + 4u);
            r->x = R(0x47);
        }
        do {
            w_sprites(m, r);
            w_wait(m, r, 1u);
        } while (--R(0x05F6) != 0u);
        R(0x05F6) = R(0x060D);
        ++R(0x03CE);
    }
    R(0x05B1) = 0x3Cu;
    do {
        w_sprites(m, r);
        w_wait(m, r, 1u);
    } while (--R(0x05B1) != 0u);
    J(mm6_fade_out(m));
    mm6_thread_kill(m, 1u);
    mm6_thread_kill(m, 2u);
    r->y = 2u;
    r->a = 0u;
}

/* ---- threads 1 and 2 --------------------------------------------------------- */

void mm6_thread_step(Mm6Machine *m, uint8_t t)
{
    uint16_t pc = m->tpc[t];
    for (;;) {
        switch (pc) {
        /* bank $3D $BEB9 (thread 2, the intro): the robots' palettes up */
        case 0xBEB9:
            J(mm6_yield(m, 0x42u));
            m->tpc[t] = 0xBEBEu;
            return;
        case 0xBEBE:
            R(0x49) = 0x30u;
            R(0x05B1) = 4u;
            /* fall through */
        case 0xBEC7:
            J(mm6_fade_from(m, 0x0Fu));
            J(mm6_fade_from(m, 0x0Bu));
            J(mm6_fade_from(m, 0x07u));
            J(mm6_fade_from(m, 0x1Fu));
            J(mm6_fade_from(m, 0x1Bu));
            J(mm6_fade_from(m, 0x17u));
            J(mm6_yield(m, 0x0Cu));
            m->tpc[t] = 0xBEEAu;
            return;
        case 0xBEEA:
            R(0x49) = (uint8_t)(R(0x49) - 0x10u);
            if (--R(0x05B1) != 0u) { pc = 0xBEC7u; continue; }
            R(0x21u + R(0x33)) = 0u;                  /* $C5E6 */
            return;
        /* $F1B0 (thread 1, the show): palettes $3A, $3B, $5F, 3 frames each */
        case 0xF1B0:
            J(mm6_palette(m, 0x3Au, 0x5Fu, t));
            J(mm6_yield(m, 3u));
            m->tpc[t] = 0xF1BAu;
            return;
        case 0xF1BA:
            J(mm6_palette(m, 0x3Bu, 0x5Fu, t));
            J(mm6_yield(m, 3u));
            m->tpc[t] = 0xF1C4u;
            return;
        case 0xF1C4:
            J(mm6_palette(m, 0x5Fu, 0x5Fu, t));
            J(mm6_yield(m, 3u));
            m->tpc[t] = 0xF1B0u;
            return;
        /* $F1D1 (thread 2, the show): palettes $60-$63, 5 frames each */
        case 0xF1D1:
        case 0xF1DB:
        case 0xF1E5:
        case 0xF1EF: {
            uint8_t k = (uint8_t)((pc - 0xF1D1u) / 10u);
            J(mm6_palette(m, (uint8_t)(0x60u + k), 0x7Fu, t));
            J(mm6_yield(m, 5u));
            m->tpc[t] = k == 3u ? 0xF1D1u : (uint16_t)(pc + 10u);
            return;
        }
        default:
            if (mm6_player_thread(m, t, pc)) { return; }
            if (mm6_blizzard_thread(m, t, pc)) { return; }   /* (R5) */
            if (mm6_yamato_thread(m, t, pc)) { return; }     /* (R5: $3987B0) */
            if (mm6_castle_thread(m, t, pc)) { return; }     /* (R6: the ending's, bank $3B) */
            mm6_fault(m, pc);
            R(0x21u + t) = 0u;
            return;
        }
    }
}

static void password_screen(Mm6Machine *m, Mm6Regs *r);

/* ---- far routines ------------------------------------------------------------- */

void mm6_far_body(Mm6Machine *m, uint32_t target, Mm6Regs *r)
{
    switch (target) {
    case 0x3C8631u: text(m, r); break;
    case 0x3C80C5u: boss_show(m, r); break;
    case 0x3DBD00u: intro(m, r); break;
    case 0x3A81F0u: mm6_spawn(m, r); break;
    case 0x3A8032u: mm6_objects_reset(m, r); break;
    case 0x3BBF66u: password_screen(m, r); break;
    default:
        if (!mm6_game_far(m, target, r) && !mm6_after_far(m, target, r) && !mm6_castle_far(m, target, r)) { mm6_fault(m, target); }
        break;
    }
}

/* ---- the stage select ($F05E) -------------------------------------------------- */

/* $F52F / $F51C: Robot Master Y beaten ($0692 bits by $F6AF/$F6B7): 1. */
static int beaten(Mm6Machine *m, uint8_t y, int second)
{
    R(0x00) = RD((second ? 0xF6BFu : 0xF6B7u) + y);
    if (second && R(0x00) == 0u) {                    /* $F523 */
        R(0x00) = RD(0xF6BFu + y);
        if (R(0x57) != RD(0xF514u + y)) { R(0x00) = RD(0xF6B7u + y); }
    }
    if (y >= 8u) { return 0; }
    return (R(0x0692u + RD(0xF6AFu + y)) & R(0x00)) != 0u;
}

/* $F6D9: all beaten: the frame's centre blinks four times. */
static void all_beaten_blink(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    for (x = 4u; x != 0u; --x) {
        r->x = x;
        R(0xDC) = 0x61u;
        R(0x0370) = 0x30u;
        ++R(0x46);
        w_wait(m, r, 2u);
        R(0x0370) = 0x0Fu;
        ++R(0x46);
        w_wait(m, r, 2u);
    }
    r->x = 0u;
}

static int stage_select(Mm6Machine *m, Mm6Regs *r)
{
    w_far(m, r, 0xF05Eu);
    w_clear(m, r);
    w_pal(m, r, 0x25u);
    r->a = 0x12u;
    w_far(m, r, 0xF06Cu);
    w_chr(m, r, 0x8Au);
    w_chr(m, r, 0x1Du);
    w_chr(m, r, 0x79u);
    w_chr(m, r, 0x7Au);
    R(0xDC) = 0x0Fu;
    r->x = 0u;
    R(0xF7) = 0u;
    R(0xF9) = 0u;
    R(0xFA) = 0u;
    r->y = 1u;
    w_far(m, r, 0xF092u);
    J(mm6_anim_set(m, r->x, 0x99u));
    r->a = 1u;
    r->y = 0u;
    R(0x0C) = 0x8Eu;
    R(0x0D) = 0xF2u;
    J(mm6_spawn_list(m, r, 0x90u, 0xF26Fu));
    R(0x04) = 1u;
    R(0x05) = 1u;
    R(0x0486) = 0x80u;
    R(0x04CB) = 0x6Fu;
    R(0x05C8) = 8u;
    R(0x06A9) = 7u;
    do {
        uint8_t y = R(0x06A9);
        int b;
        J(b = beaten(m, y, 0));
        if (b) {
            uint8_t x;
            --R(0x05C8);
            x = (uint8_t)(0x16u - R(0x06A9));
            J(b = beaten(m, y, 1));
            if (!b) { R(0x03A0u + x) = 0u; }
            J(mm6_anim_set(m, x, RD(0xF056u + y)));
            r->x = x;
            r->a = RD(0xF6C7u + R(0x06A9));
            r->y = 0u;
            w_far(m, r, 0xF0E9u);
        }
    } while ((int8_t)--R(0x06A9) >= 0);
    if (R(0x05C8) == 0u && (R(0x51) & 0x08u)) { goto chosen; }
    w_sprites(m, r);
    J(mm6_fade_in(m));
    if (R(0x05C8) == 0u) {
        J(all_beaten_blink(m, r));
        J(all_beaten_blink(m, r));
        w_pal(m, r, 0xE0u);
        r->a = 0x45u;
        w_far(m, r, 0xF118u);
        R(0x03AE) = 0u;
        w_sprites(m, r);
    }
    for (;;) {
        /* $F124: the cursor at ($04, $05) */
        R(0x0486) = RD(0xF21Cu + R(0x04));
        R(0x04CB) = RD(0xF21Fu + R(0x05));
        for (;;) {
            uint8_t y, a;
            w_wait1(m);
            w_sprites(m, r);
            if (m->mega_picture && ++m->mega_picture > 6) { return -1; }   /* (the Mega Game's picture: drawn, left) */
            if (m->mega > 1) {                        /* (the Mega Game's pick: cell mega - 2, at once) */
                R(0x04) = (uint8_t)((m->mega - 2) % 3);
                R(0x05) = (uint8_t)((m->mega - 2) / 3);
                R(0x42) = 0x10u;
                m->mega = 1;
            }
            if (R(0x42) & 0x0Fu) {
                y = (uint8_t)(R(0x42) & 3u);
                y = (uint8_t)((RD(0xF22Au + y) + R(0x04)) & 7u);
                R(0x04) = RD(0xF222u + y);
                y = (uint8_t)((R(0x42) & 0x0Cu) >> 2);
                y = (uint8_t)((RD(0xF22Au + y) + R(0x05)) & 7u);
                R(0x05) = RD(0xF222u + y);
                r->y = y;
                R(0xDC) = 0x32u;
                break;
            }
            if (!(R(0x42) & 0x90u)) { continue; }
            R(0xDC) = 0x38u;
            y = (uint8_t)((R(0x05) << 2) | R(0x04));
            r->y = y;
            a = RD(0xF22Eu + y);
            if (a & 0x80u) {
                if (R(0x05C8) != 0u) { continue; }
                a = 8u;
            }
            R(0x51) = a;
            R(0xDC) = 0x33u;
            J(mm6_fade_out(m));
            goto chosen;
        }
    }
chosen:
    /* $F193 */
    if (R(0x51) & 0x08u) {                            /* the castles: their maps (R6: mm6_castle.c) */
        w_far(m, r, (R(0x51) & 0x04u) ? 0xF6CFu : 0xF6D4u);
        return m->faults ? -1 : 0;
    }
    w_clear(m, r);
    w_far(m, r, 0xF1ABu);
    return 0;
}

int mm6_front_select(Mm6Machine *m, Mm6Regs *r)
{
    return stage_select(m, r);
}

/* ---- PASS WORD ($F2C2) ---------------------------------------------------------- */

/* Bank $3B $BF66 (far $4C): the password screen -- $0300-$033F (the grid's
 * dots) cleared, threads 1 and 2 stopped, drawn, faded in. */
static void password_screen(Mm6Machine *m, Mm6Regs *r)
{
    int x;
    for (x = 0x3F; x >= 0; --x) { R(0x0300u + (unsigned)x) = 0u; }
    R(0xF7) = 0u;
    R(0xF9) = 0u;
    R(0xF4) = 0u;
    R(0xFA) = 0u;
    r->a = 0u;
    r->x = 0xFFu;
    mm6_thread_kill(m, 1u);
    mm6_thread_kill(m, 2u);
    w_clear(m, r);
    w_pal(m, r, 0x3Fu);
    r->a = 0x14u;
    w_far(m, r, 0xBF8Cu);
    w_chr(m, r, 0x81u);
    w_sprites(m, r);
    w_chr(m, r, 0x2Du);
    w_chr(m, r, 0x1Eu);
    J(mm6_fade_in(m));
}

/* $FE5AB: a free slot from 21 down to 8 made an object of type Y (far
 * $41).  Returns 0 (none: carry set). */
static int spawn_free(Mm6Machine *m, Mm6Regs *r, uint16_t site)
{
    uint8_t x = 0x15u;
    for (;;) {
        if (R(0x03A0u + x) == 0u) { break; }
        --x;
        if (x < 8u) { r->x = x; return 0; }
    }
    r->x = x;
    w_far(m, r, site);
    return 1;
}

static uint8_t cell(Mm6Machine *m)                      /* $F3AB: the cursor's cell */
{
    return (uint8_t)(R(0x05B1) + RD(0xF55Du + R(0x05C8)));
}

/* $F2C2: the grid ($05B1 column, $05C8 row; A a dot on or off, its slot
 * kept in $0300 + cell with $80), END (Start, or past the last column),
 * checked ($F3CC): the dots give the four bytes $0692-$0695 (by the key,
 * one of the four corner cells), else PASS WORD ERROR. */
static void password(Mm6Machine *m, Mm6Regs *r)
{
    R(0xDC) = 0x15u;
    J((w_far(m, r, 0xF2ABu), w_far(m, r, 0xF2AFu)));
    r->x = 0u;
    r->y = 0x50u;
    w_far(m, r, 0xF2CDu);
    r->a = r->x;
    R(0x05B1) = r->a;
    R(0x05C8) = r->a;
    for (;;) {
        uint8_t a, y;
        /* $F2D8 */
        r->x = 0u;
        J(mm6_anim_set(m, 0u, 0xA7u));
        R(0x0486) = RD(0xF563u + R(0x05B1));
        R(0x04CB) = RD(0xF569u + R(0x05C8));
        r->y = R(0x05C8);
        w_sprites(m, r);
        do {
            w_sprites(m, r);
            w_wait1(m);
            a = R(0x42);
        } while (a == 0u);
        if (!(a & 0x10u)) {
            if (a & 0x80u) {                          /* A: a dot */
                J(y = cell(m));
                r->y = y;
                if (R(0x0300u + y) != 0u) {
                    r->x = (uint8_t)(R(0x0300u + y) & 0x7Fu);
                    R(0x0300u + y) = 0u;
                    R(0x03A0u + r->x) = 0u;
                    continue;
                }
                r->y = 1u;
                {
                    int ok;
                    J(ok = spawn_free(m, r, 0xE5B0u));
                    if (!ok) { continue; }
                }
                if (r->x == 0x10u) {
                    R(0x03A0u + r->x) = 0u;
                    continue;
                }
                J(mm6_anim_set(m, r->x, 0x9Du));
                r->y = 0u;
                R(0x0486u + r->x) = R(0x0486);
                R(0x04CBu + r->x) = R(0x04CB);
                J(y = cell(m));
                r->y = y;
                R(0x0300u + y) = (uint8_t)(r->x | 0x80u);
                continue;
            }
            /* $F348: the cursor moved */
            y = (uint8_t)((RD(0xF22Au + (a & 3u)) + R(0x05B1)) & 7u);
            a = RD(0xF54Du + y);
            if (a != 6u) {
                R(0x05B1) = a;
                y = (uint8_t)((RD(0xF22Au + ((R(0x42) & 0x0Cu) >> 2)) + R(0x05C8)) & 7u);
                R(0x05C8) = RD(0xF555u + y);
                r->y = y;
                continue;
            }
        }
        /* $F37A: END */
        for (;;) {
            R(0x04CB) = 0x5Bu;
            R(0x0486) = 0xD4u;
            r->x = 0u;
            J(mm6_anim_set(m, 0u, 0xA8u));
            r->y = 0u;
            for (;;) {
                w_sprites(m, r);
                w_wait1(m);
                if (R(0x42) & 0x90u) { break; }
                if (R(0x42) & 0x03u) { goto back; }
            }
            /* $F3CC: the check */
            {
                int k, bad = 0;
                unsigned p8, pa;
                R(0x0692) = R(0x0693) = R(0x0694) = R(0x0695) = 0xFFu;
                R(0x00) = 0u;
                R(0x0696) = 0u;
                R(0x00) = (uint8_t)((R(0x00) << 1) | (R(0x031C) >> 7));
                R(0x00) = (uint8_t)((R(0x00) << 1) | (R(0x031D) >> 7));
                R(0x00) = (uint8_t)((R(0x00) << 1) | (R(0x0322) >> 7));
                R(0x00) = (uint8_t)((R(0x00) << 1) | (R(0x0323) >> 7));
                y = R(0x00);
                a = RD(0xF56Fu + y);
                if (a & 0x80u) {
                    bad = 1;
                } else {
                    y = a;
                    R(0x0696) = RD(0xF583u + y);
                    a = RD(0xF57Fu + y);
                    p8 = 0xF58Fu + a;
                    R(0x08) = (uint8_t)p8;
                    R(0x09) = (uint8_t)(p8 >> 8);
                    pa = 0xF61Fu + a;
                    R(0x0A) = (uint8_t)pa;
                    R(0x0B) = (uint8_t)(pa >> 8);
                    for (k = 0x23; k >= 0; --k) {
                        if (R(0x0300u + (unsigned)k) == 0u) { continue; }
                        a = RD(p8 + (unsigned)k);
                        if (a & 0x80u) { continue; }
                        r->x = a;
                        if (!(R(0x0692u + a) & 0x80u)) { bad = 1; break; }
                        R(0x0692u + a) = RD(pa + (unsigned)k);
                    }
                    if (!bad && ((R(0x0692) | R(0x0693) | R(0x0694) | R(0x0695)) & 0x80u)) { bad = 1; }
                    y = (uint8_t)k;
                }
                if (!bad) {
                    for (k = 3; k >= 0; --k) {
                        a = R(0x0692u + (unsigned)k);
                        R(0x0692u + (unsigned)k) = (uint8_t)(((a & 4u) >> 1) | a);
                    }
                    r->y = 0xFFu;
                    return;
                }
                r->y = y;
            }
            /* $F45D: PASS WORD ERROR, a button, the message away */
            R(0xDC) = 0x38u;
            r->a = 0x16u;
            w_far(m, r, 0xF463u);
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $F24A */
            do { w_wait1(m); } while (!(R(0x42) & 0x90u));
            m->sp = (uint8_t)(m->sp + 2u);
            r->a = 0x17u;
            w_far(m, r, 0xF46Cu);
        }
back:
        r->y = (R(0x42) & 0x02u) ? 5u : 0u;           /* $F39D: back into the grid */
        R(0x05B1) = r->y;
    }
}

/* ---- CAPCOM PRESENTS ($D04E) ---------------------------------------------------- */

static void capcom(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_fade_out(m));
    w_chr(m, r, 0x77u);
    w_pal(m, r, 0x00u);
    w_clear(m, r);
    r->a = 0x01u;
    w_far(m, r, 0xD060u);
    w_chr(m, r, 0x81u);
    R(0xDC) = 0x0Eu;
    J(mm6_fade_in(m));
    w_wait(m, r, 0x10u);
    R(0x0624) = 2u;
    do {
        r->y = 0xCDu;
        r->x = 1u;
        w_far(m, r, 0xD07Eu);
        R(0x9B) = 0x2Eu;
        do {
            w_wait1(m);
            J(mm6_run_objects(m, r));
            w_sprites(m, r);
        } while (--R(0x9B) != 0u);
    } while (--R(0x0624) != 0u);
    w_wait(m, r, 0x40u);
    J(mm6_fade_out(m));
    R(0x03A0) = 0u;
    r->a = 0u;
}

/* ---- the title ($D0A6, $CE76) --------------------------------------------------- */

static void title_screen(Mm6Machine *m, Mm6Regs *r)
{
    r->a = 0u;
    R(0xF7) = 0u;
    R(0xF9) = 0u;
    w_far(m, r, 0xD0ACu);
    w_clear(m, r);
    w_chr(m, r, 0x0Cu);
    w_chr(m, r, 0x2Du);
    r->x = 2u;
    r->y = 0x10u;
    w_far(m, r, 0xD0C1u);
    J(mm6_anim_set(m, 2u, 0x9Bu));
    r->a = 1u;
    r->y = 0u;
    r->x = 2u;
    J(mm6_place(m, 2u, 5u));
    w_chr(m, r, 0x80u);
    w_pal(m, r, 0x20u);
    r->a = 0u;
    w_far(m, r, 0xD0DDu);
    r->x = 0u;
    r->y = 0x10u;
    w_far(m, r, 0xD0E5u);
    J(mm6_anim_set(m, 0u, 0x57u));
    r->x = 1u;
    r->y = 0x10u;
    w_far(m, r, 0xD0F1u);
    J(mm6_anim_set(m, 1u, 0xC8u));
    J(mm6_place(m, 0u, 2u));
    J(mm6_place(m, 1u, 3u));
    r->x = 1u;
    r->y = 3u;
    w_sprites(m, r);
}

/* $CE76: PRESS START / PASS WORD ($05B1) until a button, or 1339 frames
 * ($05DF/$05F6): the demo, then the intro again ($11 = 1). */
static int title_menu(Mm6Machine *m, Mm6Regs *r)
{
    R(0x11) = 0u;
    R(0x05B1) = 0u;
    R(0x05DF) = 6u;
    R(0x05F6) = 0x40u;
    for (;;) {
        if (--R(0x05F6) == 0u && --R(0x05DF) == 0u) {
            R(0xDC) = 0xF0u;
            J(mm6_fade_out(m));
            mm6_fault(m, 0x3ECE98u);                  /* the demo ($CEEA): a stage */
            return -1;
        }
        w_wait1(m);
        w_sprites(m, r);
        if ((R(0x42) & 0x10u) || (R(0x42) & 0x80u)) { break; }
        if (R(0x42) & 0x0Cu) {
            R(0xDC) = 0x32u;
            R(0x05B1) ^= 1u;
            r->y = R(0x05B1);
            R(0x04CD) = RD(0xCEE8u + r->y);
        }
    }
    R(0xDC) = 0x33u;
    return 0;
}

/* ---- thread 0 ------------------------------------------------------------------ */

void mm6_main(Mm6Machine *m)
{
    Mm6Regs r;
    int x;
    r.a = R(0x2D);
    r.x = m->sp;
    r.y = 0u;
    R(0x06AC) = 2u;
    R(0xDF) = 0xC3u;
    R(0xE0) = 1u;
    w_pal(m, &r, 0x4Bu);
    J(mm6_fade_out(m));
    w_clear(m, &r);
    w_pal(m, &r, 0x00u);
    r.a = 0x1Fu;                                      /* the copyright */
    w_far(m, &r, 0xCCD0u);
    w_chr(m, &r, 0x81u);
    J(mm6_fade_in(m));
    w_wait(m, &r, 0x78u);
    J(capcom(m, &r));
    for (;;) {
        /* $CCE7 */
        w_far(m, &r, 0xCCE7u);                        /* the intro */
        if (m->faults) { return; }
        r.y = 2u;
        mm6_thread_kill(m, 2u);
        r.a = 0u;
        J(title_screen(m, &r));
        R(0x03A0) = 0u;
        R(0x03A1) = 0u;
        R(0x03A2) = 0u;
        w_sprites(m, &r);
        R(0x03A1) = 1u;
        J(mm6_fade_in(m));
        R(0x03A2) = 1u;
        R(0xDC) = 0x19u;
        {
            int t;
            J(t = title_menu(m, &r));
            if (t < 0) { return; }
        }
        if (R(0x11) == 0u) { break; }
    }
    if (R(0x05B1) != 0u) {                            /* PASS WORD ($F2C2) */
        J(mm6_fade_out(m));
        J(password(m, &r));
    }
    w_far(m, &r, 0xCD24u);
    J(mm6_fade_out(m));
    w_sprites(m, &r);
    for (x = 9; x >= 0; --x) { R(0x0688u + (unsigned)x) = 0x80u; }
    R(0x06A1) = 0u;
    R(0xA9) = 2u;
    for (;;) {
        /* $CD41 */
        r.y = 2u;
        mm6_thread_kill(m, 2u);
        {
            int s;
            J(s = stage_select(m, &r));
            if (s < 0) { return; }
        }
        if (mm6_stage_main(m, &r) < 0) { return; }    /* $CD49: the stage (R3, R4) */
    }
}
