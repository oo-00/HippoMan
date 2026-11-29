/* mm6_castle.c -- Mega Man 6's castles, transcribed (docs/MM456_PORT_PLAN.md,
 * R6): the two castles' maps (bank $3B $BA9D / $BB06).  See mm6_castle.h. */
#include "core/mm6_castle.h"

#include "core/mm6_front.h"
#include "core/mm6_game.h"
#include "core/mm6_objects.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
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

/* $CA59 / $CA71 with their registers: X down 4, Y $FF, A 1. */
static void w_fade_sub(Mm6Machine *m, Mm6Regs *r, uint8_t x)
{
    J(mm6_fade_sub(m, x));
    r->x = (uint8_t)(x - 4u);
    r->y = 0xFFu;
    r->a = 1u;
}

static void w_fade_from(Mm6Machine *m, Mm6Regs *r, uint8_t x)
{
    J(mm6_fade_from(m, x));
    r->x = (uint8_t)(x - 4u);
    r->y = 0xFFu;
    r->a = 1u;
}

/* ---- the maps (bank $3B) -------------------------------------------------------- */

/* $3FF6D9: the frame's centre blinks four times (the select's; sound $61). */
static void blink(Mm6Machine *m, Mm6Regs *r)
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

/* $BCDE: the blinks twice, a second apart. */
static void blinks(Mm6Machine *m, Mm6Regs *r)
{
    J(blink(m, r));
    w_wait(m, r, 0x3Cu);
    r->y = 2u;
    blink(m, r);                                      /* (JMP $F6D9) */
}

/* $BC55: the sprites from $05DF ($8C, $E1E1: the way's own sprites below). */
static void map_sprites(Mm6Machine *m, Mm6Regs *r)
{
    R(0x8C) = R(0x05DF);
    J(mm6_draw_sprites_from(m, r));
}

/* $BC46: A + 1 frames of the sprites drawn. */
static void map_frames(Mm6Machine *m, Mm6Regs *r, uint8_t a)
{
    R(0x05B1) = a;
    do {
        J(map_sprites(m, r));
        w_wait1(m);
    } while ((int8_t)--R(0x05B1) >= 0);
}

/* $BBF0: the way's steps from Y to $07 ($BC86: bit 7 a step not drawn, the
 * low nibble its kind -- the tile $BC7E, attributes $BC76, the step $BC66
 * / $BC6E), each a sprite at ($04, $05) from OAM X; with $063B each is
 * drawn and 4 frames shown (sound $62).  $BC3D: X and Y kept ($063C, $06). */
static void map_way(Mm6Machine *m, Mm6Regs *r)
{
    while (r->y != R(0x07)) {
        uint8_t a = RD(0xBC86u + r->y), k;
        ++r->y;
        R(0x06) = r->y;
        k = (uint8_t)(a & 0x0Fu);
        r->y = k;
        if (!(a & 0x80u)) {
            R(0x0201u + r->x) = RD(0xBC7Eu + k);
            R(0x0202u + r->x) = RD(0xBC76u + k);
            R(0x0200u + r->x) = R(0x05);
            R(0x0203u + r->x) = R(0x04);
            r->x = (uint8_t)(r->x + 4u);
        }
        R(0x04) = (uint8_t)(RD(0xBC66u + k) + R(0x04));
        r->a = (uint8_t)(RD(0xBC6Eu + k) + R(0x05));
        R(0x05) = r->a;
        if (R(0x063B) != 0u) {
            R(0xDC) = 0x62u;
            J(map_frames(m, r, 3u));
        }
        r->y = R(0x06);
    }
    R(0x063C) = r->x;
    R(0x06) = r->y;
    J(map_sprites(m, r));
}

/* $BA9D (far $48: Dr. Wily's castle) / $BB06 (far $49: Mr. X's): the map
 * drawn (the text writer, far $00 with $42/$41), faded in, the centre's
 * blinks, the way to stage $51 | 8 so far, then its next steps a frame
 * group at a time, the marker (slot $0E + ($51 & 3), animation $A5). */
static void map(Mm6Machine *m, Mm6Regs *r, int wily)
{
    r->a = wily ? 0x12u : 0x11u;
    R(0xDC) = r->a;
    w_clear(m, r);
    mm6_far(m, wily ? 0xBAA4u : 0xBB0Du, r);         /* the objects' lists (far $42) */
    r->a = wily ? 0x41u : 0x42u;
    mm6_far(m, wily ? 0xBAAAu : 0xBB13u, r);         /* the map's screen (far $00) */
    w_chr(m, r, wily ? 0xC7u : 0xC9u);
    w_chr(m, r, wily ? 0x6Du : 0x6Fu);
    r->a = wily ? 0xDAu : 0xDBu;
    R(0x06A9) = r->a;
    w_pal(m, r, r->a);
    R(0x0C) = wily ? 0xE6u : 0x9Fu;
    R(0x0D) = r->a = wily ? 0xBAu : 0xBBu;
    J(mm6_spawn_list(m, r, 0x60u, 0xF26Fu));         /* $F254 */
    w_sprites(m, r);
    R(0x0C) = wily ? 0xF6u : 0xAFu;
    R(0x0D) = wily ? 0xBAu : 0xBBu;
    R(0x04) = wily ? 0x20u : 0x10u;
    R(0x05) = wily ? 0x67u : 0xBFu;
    r->a = wily ? 0x94u : 0xB0u;
    R(0x05DF) = r->a;
    /* $BB4C */
    J(mm6_fade_in(m));
    w_wait(m, r, 0xF0u);
    w_wait(m, r, 0xB4u);
    J(blinks(m, r));
    r->a = 1u;
    R(0x06A0) = 1u;
    w_pal(m, r, R(0x06A9));
    r->a = 0u;
    R(0x06A0) = 0u;
    w_wait(m, r, 0x1Eu);
    J(mm6_spawn_list(m, r, 0x60u, 0xF26Fu));         /* $F254 */
    r->a = (uint8_t)(R(0x51) | 8u);
    R(0x51) = r->a;
    {                                                 /* $BBD6: the way so far */
        r->y = RD(0xBC5Du + (R(0x51) & 4u));
        R(0x063B) = 0u;
        r->a = RD(0xBC5Du + (R(0x51) & 7u));
        R(0x07) = r->a;
        r->x = 0u;
        J(map_way(m, r));
    }
    J(map_frames(m, r, 0x3Cu));
    R(0x00) = (uint8_t)(R(0x51) & 3u);
    r->x = (uint8_t)(0x0Eu + R(0x00));
    r->y = 0xA5u;
    J(mm6_anim_set(m, r->x, r->y));                   /* $E522 */
    r->a = 1u;
    r->y = 0u;
    {                                                 /* $BBBF: the way on, drawn */
        r->x = R(0x063C);
        r->y = (uint8_t)(R(0x51) - 7u);
        r->a = RD(0xBC5Du + r->y);
        R(0x07) = r->a;
        r->y = R(0x06);
        r->a = 1u;
        R(0x063B) = 1u;
        J(map_way(m, r));
    }
    J(map_frames(m, r, 0x78u));
    J(mm6_fade_out(m));
}

/* ---- the ending (bank $3B $876E) ------------------------------------------------- */

static void e_far(Mm6Machine *m, Mm6Regs *r, uint8_t a, uint16_t site)   /* LDA #a; JSR $CB28 (far $00: the text) */
{
    r->a = a;
    mm6_far(m, site, r);
}

static void e_clear_slots(Mm6Machine *m, Mm6Regs *r, int all)   /* slots 22 down to 0 (BPL) or 1 (BNE) freed */
{
    uint8_t x = 0x16u;
    r->a = 0u;
    do { R(0x03A0u + x) = 0u; } while (all ? (int8_t)--x >= 0 : --x != 0u);
    r->x = x;
}

static void e_frames(Mm6Machine *m, Mm6Regs *r, uint16_t at, uint8_t n, int sprites)   /* $05B1 / $0624 frames */
{
    R(at) = n;
    do {
        w_wait1(m);
        if (sprites) { w_sprites(m, r); }
    } while (--R(at) != 0u);
}

/* $3B8B94: the palette's first four down a step every 16 frames, after 60. */
static void e_fade4(Mm6Machine *m, Mm6Regs *r)
{
    int k;
    w_wait(m, r, 0x3Cu);
    for (k = 0; k < 4; ++k) {
        w_fade_sub(m, r, 3u);
        w_wait(m, r, 0x10u);
    }
}

/* $3B8B63: palette $F1 kept and faded up from $30 ($E0D6: palette 3, 5
 * frames a step), four times. */
static void e_rise4(Mm6Machine *m, Mm6Regs *r)
{
    int k;
    R(0x49) = 0x30u;
    for (k = 0; k < 4; ++k) {
        w_pal(m, r, 0xF1u);
        J(mm6_palette_keep(m));
        r->x = 0xFFu;
        r->a = R(0x0360);
        m->sp = (uint8_t)(m->sp - 2u);                /* JSR $E0D6: X = 3, $E0ED */
        w_fade_from(m, r, 3u);
        w_wait(m, r, 5u);
        r->a = (uint8_t)(R(0x49) - 0x10u);
        R(0x49) = r->a;
        m->sp = (uint8_t)(m->sp + 2u);
    }
}

/* $3B8C91: $01 + 1 sprites at OAM X from $8D84/$8D6C by Y (down), tile $00. */
static void e_letters(Mm6Machine *m, Mm6Regs *r)
{
    do {
        R(0x0200u + r->x) = RD(0x8D84u + r->y);
        R(0x0201u + r->x) = R(0x00);
        R(0x0202u + r->x) = 0x20u;
        R(0x0203u + r->x) = RD(0x8D6Cu + r->y);
        r->x = (uint8_t)(r->x + 4u);
        --r->y;
        r->a = --R(0x01);
    } while (!(r->a & 0x80u));
}

/* $3B8CB1: 9 + 9 sprites (tiles 0 and 1) from $8D48-$8D63, $8C after
 * them; Mega Man's animation for the Robot Master ($F204). */
static void e_rows(Mm6Machine *m, Mm6Regs *r)
{
    int k;
    r->x = 0u;
    for (k = 0; k < 2; ++k) {
        r->y = 8u;
        do {
            R(0x0200u + r->x) = RD((k ? 0x8D5Au : 0x8D48u) + r->y);
            R(0x0201u + r->x) = (uint8_t)k;
            R(0x0202u + r->x) = 0u;
            R(0x0203u + r->x) = RD((k ? 0x8D63u : 0x8D51u) + r->y);
            r->x = (uint8_t)(r->x + 4u);
        } while ((int8_t)--r->y >= 0);
    }
    R(0x8C) = r->x;
    r->x = 0u;
    r->y = RD(0xF204u + R(0x05B3));
    J(mm6_anim_set(m, 0u, r->y));
    r->a = 1u;
    r->y = 0u;
}

void mm6_ending(Mm6Machine *m, Mm6Regs *r)
{
    /* the Capsule's last ($399187): faded out, $F4 = 0, JMP $D1F3 */
    J(mm6_fade_out(m));
    r->a = 0u;
    R(0xF4) = 0u;
    r->a = 0x3Bu;
    mm6_bank_push(m, 0x3Bu, r->x);                    /* JSR $CB91 (the banks kept on the stack) */
    /* $3B876E */
    e_clear_slots(m, r, 1);
    R(0x063D) = 0u; R(0x063E) = 0u; R(0x063F) = 0u; R(0x0640) = 0u;
    R(0x57) = 0u; R(0xF7) = 0u; R(0xF8) = 0u; R(0xF9) = 0u; R(0xFA) = 0u;
    R(0x069D) = 0u; R(0x069C) = 0u; R(0xF1) = 0u;
    w_wait1(m);
    w_clear(m, r);
    J(mm6_fade_out(m));
    R(0xFB) = 1u;
    e_far(m, r, 0x8Fu, 0x87A5u);                      /* Wily's castle falling */
    w_pal(m, r, 0x52u);
    R(0x0C) = 0x9Cu;
    r->a = 0x8Du;
    R(0x0D) = 0x8Du;
    J(mm6_spawn_list(m, r, 0x60u, 0xF26Fu));         /* $F254 */
    w_wait1(m);
    w_sprites(m, r);
    w_chr(m, r, 0x7Bu);
    w_chr(m, r, 0xDEu);
    J(mm6_fade_in(m));
    w_wait(m, r, 0xB4u);
    J(mm6_fade_out(m));
    e_clear_slots(m, r, 1);
    w_chr(m, r, 0x81u);
    w_clear(m, r);
    e_far(m, r, 0x91u, 0x87E8u);
    e_far(m, r, 0x90u, 0x87EEu);
    R(0xF1) = 8u;
    e_far(m, r, 0x90u, 0x87F8u);
    w_chr(m, r, 0xD6u);
    w_pal(m, r, 0xE4u);
    R(0x06AC) = 2u;
    w_pal(m, r, 0xF0u);
    w_chr(m, r, 0x74u);
    R(0x0458) = 0x24u;
    R(0x0486) = 0xB0u;
    r->a = 0x67u;
    R(0x04CB) = 0x67u;
    R(0x03A0) = 0x67u;
    r->x = 0u;
    R(0x03B7) = 0u;
    r->y = 0x7Eu;
    J(mm6_anim_set(m, 0u, 0x7Eu));
    r->a = 1u;
    r->y = 0u;
    w_sprites(m, r);
    J(mm6_fade_in(m));
    e_frames(m, r, 0x05B1u, 0x5Eu, 1);
    r->y = 0x7Fu;
    J(mm6_anim_set(m, r->x, 0x7Fu));
    r->a = 1u;
    r->y = 0u;
    e_frames(m, r, 0x05B1u, 0x30u, 1);
    w_pal(m, r, 0xEEu);
    r->a = 0u;
    R(0x03A0) = 0u;
    R(0xDC) = 0x57u;
    w_sprites(m, r);
    w_wait(m, r, 0x60u);
    w_pal(m, r, 0xF3u);
    w_wait(m, r, 0x10u);
    w_pal(m, r, 0xF2u);
    w_wait(m, r, 0x10u);
    w_pal(m, r, 0xEFu);
    w_wait(m, r, 0x40u);
    R(0xFA) = 1u;
    w_wait1(m);
    R(0x06A6) = 0x27u;
    R(0xF1) = 8u;
    R(0x069F) = 8u;
    e_far(m, r, 0x92u, 0x88A5u);
    R(0x05B1) = 0x93u;
    do {                                              /* $88AE: the texts $93-$96 */
        J(e_fade4(m, r));
        R(0xF1) = 8u;
        R(0x069F) = 0u;
        e_far(m, r, 0x97u, 0x88BCu);
        J(e_rise4(m, r));
        R(0x06A6) = 0x27u;
        R(0xF1) = 8u;
        R(0x069F) = 8u;
        e_far(m, r, R(0x05B1), 0x88D2u);
        w_wait(m, r, 0x5Au);
        r->a = ++R(0x05B1);
    } while (r->a != 0x97u);
    r->a = 0xFFu;
    R(0x05B1) = 0xFFu;
    do { w_wait1(m); } while (--R(0x05B1) != 0u);
    J(mm6_fade_out(m));
    w_clear(m, r);
    w_pal(m, r, 0xEDu);
    R(0xDC) = 8u;
    w_chr(m, r, 0xD1u);
    w_chr(m, r, 0x81u);
    w_wait1(m);
    e_far(m, r, 0x70u, 0x8910u);
    J(mm6_fade_in(m));
    w_wait(m, r, 0x72u);
    w_wait(m, r, 0xADu);
    J(mm6_fade_out(m));
    r->a = 0u;
    R(0x05B1) = 0u;
    R(0x064F) = 0u;
    R(0x05C8) = 0x71u;
    w_pal(m, r, 1u);
    do {                                              /* $8936: the eight Robot Masters */
        uint8_t y;
        r->y = R(0x05B1);
        r->a = RD(0x8BC2u + r->y);
        R(0x05B3) = r->a;
        w_wait1(m);
        J(mm6_stage_load(m, r));                      /* $DBD7: his stage */
        y = R(0x05B3);
        r->y = y;
        R(0xDC) = RD(0x8D10u + y);
        r->y = RD(0x8D28u + y);
        r->x = 8u;
        mm6_far(m, 0x8953u, r);                       /* him into slot 8 (far $41) */
        w_wait1(m);
        R(0xEF) = 1u;
        y = R(0x05B3);
        r->y = y;
        w_pal(m, r, RD(0x8D40u + y));
        y = R(0x05B3);
        r->y = y;
        r->a = RD(0x8D20u + y);
        R(0x04CB) = r->a;
        R(0x04D3) = r->a;
        r->a = RD(0x8D18u + y);
        R(0x57) = r->a;
        R(0x046F) = r->a;
        R(0x0477) = r->a;
        r->a = 0xB0u;
        R(0x048E) = 0xB0u;
        J(mm6_screen_draw(m, r));                     /* $DC66 */
        w_wait1(m);
        y = R(0x05B3);
        r->y = y;
        w_chr(m, r, RD(0x8D30u + y));
        w_wait1(m);
        w_chr(m, r, 0x76u);
        w_wait1(m);
        y = R(0x05B3);
        r->y = y;
        w_chr(m, r, RD(0x8D38u + y));
        w_wait(m, r, 8u);
        J(mm6_fade_in(m));
        y = R(0x05B3);
        r->y = y;
        R(0x060D) = RD(0x8D00u + y);
        r->a = RD(0x8D08u + y);
        R(0x0624) = r->a;
        do {                                          /* $89BD: Mega Man steps on, the objects run */
            r->a = (uint8_t)(R(0xF3) & 0x2Fu);
            if (r->a == 0u) {
                r->a = (uint8_t)((R(0x0486) + 0x10u) & 0xF0u);
                R(0x0486) = r->a;
                if (r->a == 0u) { r->a = 0x10u; R(0x0486) = 0x10u; }
            }
            w_wait1(m);
            J(mm6_run_objects(m, r));
            if (m->faults) { return; }
            w_sprites(m, r);
        } while (--R(0x060D) != 0u || --R(0x0624) != 0u);
        J(mm6_fade_out(m));
        R(0xDC) = 0x64u;
        R(0x0486) = 0x80u;
        R(0x04CB) = 0x78u;
        r->a = 0x24u;
        R(0x0458) = 0x24u;
        e_clear_slots(m, r, 0);
        r->a = 1u;
        R(0x03A0) = 1u;
        w_pal(m, r, 0xEDu);
        w_clear(m, r);
        J(e_rows(m, r));
        J(mm6_draw_sprites_from(m, r));               /* $E1E1 */
        r->a = 0u;
        R(0x069F) = 0u;
        R(0xF1) = 0u;
        e_far(m, r, 0xA7u, 0x8A26u);
        r->x = 0x19u;
        J(mm6_thread_create(m, 0x19u));               /* thread 2: the letters slide ($3B8C05) */
        r->y = RD(0xC632u + 0x19u);
        r->a = RD(0xC683u + 0x19u);
        w_chr(m, r, 0x8Au);
        J(mm6_fade_in(m));
        e_frames(m, r, 0x0624u, 0x70u, 0);
        r->x = 0u;
        r->y = RD(0xF1FCu + R(0x05B3));
        J(mm6_anim_set(m, 0u, r->y));
        r->a = 1u;
        r->y = 0u;
        R(0x069F) = 1u;
        e_far(m, r, R(0x05C8), 0x8A58u);             /* his name, his weapon */
        ++R(0x05C8);
        r->a = R(0x05C8);
        R(0x069F) = r->a;
        e_far(m, r, r->a, 0x8A65u);
        ++R(0x05C8);
        e_frames(m, r, 0x0624u, 0xB4u, 0);
        J(mm6_fade_out(m));
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        r->a = (uint8_t)((R(0x05B1) + 1u) & 7u);
        R(0x05B1) = r->a;
    } while (r->a != 0u);
    /* $8A91: the credits */
    w_clear(m, r);
    r->a = 0u;
    R(0xF1) = 0u;
    R(0x03A0) = 0u;
    R(0xFB) = 1u;
    w_sprites(m, r);
    w_wait1(m);
    r->x = 0u;
    R(0x00) = 0u;
    r->y = 0x17u;
    R(0x01) = 7u;
    J(e_letters(m, r));
    R(0x01) = 7u;
    J(e_letters(m, r));
    R(0x00) = 1u;
    R(0x01) = 7u;
    J(e_letters(m, r));
    w_wait1(m);
    R(0xF1) = 8u;
    R(0x05B1) = 0x81u;
    e_far(m, r, 0x81u, 0x8AD0u);
    w_wait(m, r, 0x20u);
    R(0xDC) = 0x0Au;
    w_chr(m, r, 0x81u);
    w_chr(m, r, 0xD1u);
    r->x = 0x15u;
    J(mm6_thread_create(m, 0x15u));                   /* thread 2: the scroll ($3B8BCA) */
    r->y = RD(0xC632u + 0x15u);
    r->a = 0u;
    R(0xF7) = 0u;
    R(0xF9) = 0u;
    R(0xFA) = 0u;
    R(0x05C8) = 0u;
    R(0x069F) = 0u;
    J(mm6_fade_in(m));
    w_pal(m, r, 0xEDu);
    w_wait1(m);
    r->a = 0u;
    R(0x0624) = 0u;
    for (;;) {                                        /* $8B0C: a text each time the scroll passes a screen */
        do { w_wait1(m); r->a = R(0xFA); } while (r->a == R(0x05C8));
        w_wait1(m);
        R(0xF1) ^= 8u;
        ++R(0x05B1);
        ++R(0x05C8);
        r->a = R(0x05B1);
        if (r->a == 0x88u) { break; }
        mm6_far(m, 0x8B2Cu, r);
    }
    r->a = (uint8_t)(R(0xF1) ^ 8u);
    R(0xF1) = r->a;
    ++R(0x0624);
    w_pal(m, r, 0xF6u);
    w_wait(m, r, 0x3Cu);
    R(0x06AC) = 4u;
    r->a = 0x88u;
    R(0x069F) = 0x88u;
    mm6_far(m, 0x8B50u, r);
    w_wait1(m);
    do { w_wait1(m); } while (!(R(0x40) & 0x10u));
    if (m->mega) { m->mega_result = MM6_MEGA_ENDING; }   /* (the Mega Game: the credits done -- its RESET taken as the end) */
    mm6_fault(m, 0x3B8B60u);                          /* JMP RESET (the lift stops here) */
}

/* ---- the ending's threads (thread 2; bank $3B) ------------------------------------ */

/* $3B8C7C: 8 sprites from OAM X moved right by A. */
static void e_slide(Mm6Machine *m, Mm6Regs *r, uint8_t a)
{
    R(0x00) = a;
    r->y = 7u;
    do {
        r->a = (uint8_t)(R(0x0203u + r->x) + R(0x00));
        R(0x0203u + r->x) = r->a;
        r->x = (uint8_t)(r->x + 4u);
    } while ((int8_t)--r->y >= 0);
}

int mm6_castle_thread(Mm6Machine *m, uint8_t t, uint16_t pc)
{
    Mm6Regs r;
    int k;
    r.a = (uint8_t)pc;                                /* (a thread's start: A its address's low byte, */
    r.x = RD(0xC5C3u + t);                            /*  X its stack's top $C5C3, Y the thread; $3EC5AF) */
    r.y = t;
    switch (pc) {
    case 0x8C05:                                      /* $19: the letters slide in (6 and 4 a frame) */
        J(mm6_yield(m, 1u));
        m->tpc[t] = 0x8C08u;
        return 1;
    case 0x8C08:
        r.x = 0u;
        for (k = 0; k < 2; ++k) {
            r.y = 8u;
            do {
                r.a = (uint8_t)(R(0x0203u + r.x) + (k ? 4u : 6u));
                R(0x0203u + r.x) = r.a;
                r.x = (uint8_t)(r.x + 4u);
            } while ((int8_t)--r.y >= 0);
        }
        R(0x8C) = r.x;
        R(0x05DF) = R(0x00); R(0x05F6) = R(0x01); R(0x060E) = R(0x02); R(0x0625) = R(0x08);
        R(0x05B2) = R(0x09); R(0x05C9) = R(0x0A); R(0x05E0) = R(0x0B);
        J(mm6_draw_sprites_from(m, &r));
        R(0x00) = R(0x05DF); R(0x01) = R(0x05F6); R(0x02) = R(0x060E); R(0x08) = R(0x0625);
        R(0x09) = R(0x05B2); R(0x0A) = R(0x05C9); R(0x0B) = R(0x05E0);
        J(mm6_yield(m, 1u));                          /* (JMP $8C05: JSR $C62B) */
        m->tpc[t] = 0x8C08u;
        return 1;
    case 0x9F93:                                      /* $17 (bank $39): the Capsule's flash -- palette $F4, */
        J(mm6_palette(m, 0xF4u, r.x, r.y));           /*  then $CC faded up in four steps ($39810C) */
        r.a = 0xCCu;
        m->sp = (uint8_t)(m->sp - 2u);                /* JSR $810C */
        R(0x062C) = 0xCCu;
        J(mm6_palette(m, 0xCCu, r.x, 2u));
        J(mm6_palette_keep(m));
        R(0x49) = 0x30u;
        R(0xF5) = RD(0x8139u + 2u);
        R(0xF6) = RD(0x813Cu + 2u);
        m->ty[t] = 0u;
        /* fall through */
    case 0x9F94: {                                    /* (a step: $E0DE, 5 frames) */
        int k = m->ty[t];
        if (k < 3) { m->sp = (uint8_t)(m->sp - 2u); } /* JSR $8136 thrice, then into it */
        J(mm6_fade_from(m, 0x1Fu));
        J(mm6_fade_from(m, 0x0Bu));
        J(mm6_fade_from(m, 0x07u));
        J(mm6_fade_from(m, 0x03u));
        J(mm6_yield(m, 5u));
        m->tpc[t] = 0x9F95u;
        return 1;
    }
    case 0x9F95: {
        int k = m->ty[t];
        R(0x49) = (uint8_t)(R(0x49) - 0x10u);
        if (k < 3) { m->sp = (uint8_t)(m->sp + 2u); }  /* its RTS */
        m->ty[t] = (uint8_t)(k + 1);
        if (k + 1 < 4) { pc = 0x9F94u; return mm6_castle_thread(m, t, pc); }
        m->sp = (uint8_t)(m->sp + 2u);                /* $810C's RTS */
        R(0x21u + R(0x33)) = 0u;                      /* JMP $C5E6 */
        return 1;
    }
    case 0xBCEB:                                      /* $18 (bank $3B): palette $CC, four steps down ($BD04) */
        J(mm6_palette(m, 0xCCu, r.x, r.y));
        R(0x05E7) = 0u;
        m->ty[t] = 0u;
        /* fall through */
    case 0xBCEC:
        m->sp = (uint8_t)(m->sp - 2u);                /* JSR $BD04 */
        J(mm6_fade_sub(m, 0x1Fu));
        J(mm6_fade_sub(m, 0x0Bu));
        J(mm6_fade_sub(m, 0x07u));
        J(mm6_fade_sub(m, 0x03u));
        J(mm6_yield(m, 5u));
        m->tpc[t] = 0xBCEDu;
        return 1;
    case 0xBCED:
        m->sp = (uint8_t)(m->sp + 2u);                /* its RTS */
        if (++m->ty[t] < 4u) { return mm6_castle_thread(m, t, 0xBCECu); }
        R(0x21u + R(0x33)) = 0u;                      /* JMP $C5E6 */
        return 1;
    case 0x8BCA:                                      /* $15: the credits' scroll, a line every other frame */
        J(mm6_yield(m, 1u));
        m->tpc[t] = 0x8BCDu;
        return 1;
    case 0x8BCD:
        if (R(0x0624) == 0u && !(R(0xF3) & 1u)) {
            r.a = (uint8_t)(R(0xF9) + 1u);
            R(0xF9) = r.a;
            if (r.a == 0xF0u) {
                R(0xF9) = 0u;
                ++R(0xFA);
            }
        }
        r.x = 0u;
        J(e_slide(m, &r, 1u));
        J(e_slide(m, &r, 2u));
        J(e_slide(m, &r, 3u));
        R(0x8C) = r.x;
        J(mm6_draw_sprites_from(m, &r));
        J(mm6_run_objects(m, &r));
        J(mm6_yield(m, 1u));                          /* (JMP $8BCA: JSR $C62B) */
        m->tpc[t] = 0x8BCDu;
        return 1;
    default:
        return 0;
    }
}

/* ---- far routines --------------------------------------------------------------- */

int mm6_castle_far(Mm6Machine *m, uint32_t target, Mm6Regs *r)
{
    switch (target) {
    case 0x3BBA9Du: map(m, r, 1); return 1;
    case 0x3BBB06u:
        if (m->castle != 0u) {                        /* MM6_CASTLE=n (tools/mm6_knobs.lua): $51 = 7 + n */
            uint8_t n = m->castle;
            m->castle = 0u;
            if (n >= 9u) { n = 1u; m->ending = 1u; }  /* (9: stage 1, then the ending at once) */
            R(0x51) = (uint8_t)(7u + n);
            if (n >= 5u) { map(m, r, 1); return 1; }
        }
        map(m, r, 0);
        return 1;
    default: return 0;
    }
}
