/* mm5_castle.c -- Mega Man 5's scenes between the castle stages
 * (docs/MM456_PORT_PLAN.md, Q6): bank $17 $9272-$97EA, transcribed.
 * See mm5_castle.h. */
#include "core/mm5_castle.h"

#include "core/mm5_front.h"
#include "core/mm5_ending.h"
#include "core/mm5_objects.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* $179601: the walker's sprite ($08: its OAM offset, $09: its frames' row)
 * for stage $6C; $9D = 0. */
static void walker_at(Mm5Machine *m)
{
    uint8_t y = (uint8_t)(R(0x6C) << 1);
    R(0x08) = RD(0x9B22u + y);
    R(0x09) = RD(0x9B23u + y);
    R(0x9D) = 0u;
}

/* $179614: a frames, the walker's frame each ($9B42-$9B52 by $9D / 4);
 * $0C-$0E the count and the caller's X and Y. */
static void walker_frames(Mm5Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    R(0x0C) = a;
    R(0x0D) = x;
    R(0x0E) = y;
    do {
        uint8_t v, yy = R(0x09), xx;
        v = (uint8_t)((R(0x9D) >> 2) & 0x0Fu);
        if (v >= RD(0x9B42u + yy)) { v = 0u; R(0x9D) = 0u; }
        yy = (uint8_t)(v + R(0x09));
        xx = RD(0x9B43u + yy);
        R(0x0B) = RD(0x9B50u + xx);
        yy = R(0x08);
        do {
            R(0x0201u + yy) = RD(0x9B51u + xx);
            R(0x0202u + yy) = RD(0x9B52u + xx);
            yy = (uint8_t)(yy + 4u);
            xx = (uint8_t)(xx + 2u);
        } while ((int8_t)--R(0x0B) >= 0);
        ++R(0x9D);
        mm5_wait(m, 1u);
    } while (--R(0x0C) != 0u);
}

/* $17965D: 512 frames, then the map's cell blinks eight times (sound $17). */
static void blink(Mm5Machine *m, uint8_t x)
{
    mm5_wait(m, 0u);
    mm5_wait(m, 0u);
    R(0x02) = 2u;
    mm5_sfx(m, 0x17u, x);
    R(0x03) = 8u;
    do {
        R(0x0610) = (uint8_t)(R(0x0610) ^ 0x3Fu);
        R(0x18) = 0xFFu;
        mm5_wait(m, 8u);
    } while (--R(0x03) != 0u);
}

/* $17968A: the map's CHR ($EA/$EB), $EC = 8 and 16 colours from $9824 + y;
 * $27 = $11, $26 = $10. */
static void map_palette(Mm5Machine *m, uint8_t y)
{
    uint8_t x;
    R(0xEA) = RD(0x9822u + y);
    R(0xEB) = RD(0x9823u + y);
    R(0xEC) = 8u;
    for (x = 0u; x != 0x10u; ++x, ++y) {
        R(0x0620u + x) = R(0x0600u + x) = RD(0x9824u + y);
        R(0x0610u + x) = R(0x0630u + x) = RD(0x9846u + x);
    }
    R(0x27) = 0x11u;
    R(0x26) = 0x10u;
}

/* $1796CA: a bytes of OAM from $985E + y. */
static void map_sprites(Mm5Machine *m, uint8_t y, uint8_t a)
{
    uint8_t x = 0u;
    R(0x00) = a;
    do {
        R(0x0200u + x) = RD(0x985Eu + y);
        ++y;
        ++x;
    } while (x != R(0x00));
}

/* $1797A3: the path's pieces walked ($10: a bit each, from piece y), $26
 * and $6C a stage on for each; the map's 32 colours ($98B6).  Leaves $11
 * at the next piece; returns its X (Y is $FF after). */
static uint8_t path_walked(Mm5Machine *m, uint8_t a, uint8_t y, uint8_t x)
{
    R(0x10) = a;
    R(0x11) = y;
    for (;;) {
        int c;
        uint16_t p;
        R(0x02) = RD(0x99D6u + y);
        R(0x03) = RD(0x99DEu + y);
        p = (uint16_t)(R(0x02) | (R(0x03) << 8));
        R(0x04) = RD(p);
        c = R(0x10) & 1u;
        R(0x10) = (uint8_t)(R(0x10) >> 1);
        if (!c) { break; }
        ++R(0x26);
        ++R(0x6C);
        y = 1u;
        x = R(0x9F);
        while (R(0x04) != 0u) {
            R(0x0200u + x) = RD(p + y);
            ++y;
            ++x;
            --R(0x04);
        }
        R(0x9F) = x;
        y = ++R(0x11);
        if (y == 0u) { break; }
    }
    {
        int i;
        for (i = 0x1F; i >= 0; --i) {
            R(0x0600u + (unsigned)i) = R(0x0620u + (unsigned)i) = RD(0x98B6u + (unsigned)i);
        }
    }
    R(0x18) = 0xFFu;
    return x;
}

/* $1797EA: the next piece ($11) drawn four sprites at a time, sound $18
 * each, the walker's frames between (4); the X and Y it leaves in xp, yp. */
static void path_next(Mm5Machine *m, uint8_t *xp, uint8_t *yp)
{
    uint8_t y = R(0x11), x = *xp;
    uint16_t p;
    R(0x02) = RD(0x99D6u + y);
    R(0x03) = RD(0x99DEu + y);
    p = (uint16_t)(R(0x02) | (R(0x03) << 8));
    y = 0u;
    R(0x04) = RD(p);
    if (R(0x04) != 0u) {
        x = R(0x9F);
        ++y;
        for (;;) {
            R(0x05) = 4u;
            mm5_sfx(m, 0x18u, x);
            for (;;) {
                R(0x0200u + x) = RD(p + y);
                ++y;
                ++x;
                if (--R(0x04) == 0u) { goto done; }
                if (--R(0x05) == 0u) { break; }
            }
            walker_frames(m, 4u, x, y);
        }
    }
done:
    *xp = x;
    *yp = y;
}

/* $179272 / $1792CD-$17932E: a castle's map (Proto Man's: colours y = 0,
 * the stages' bits $6F & $0F from piece 0, $26 = 8; Wily's: y = $12,
 * $6F >> 4 from piece 4, $26 = $0C), the stages beaten walked, the next
 * one's path drawn; $26 = $6C the stage to play. */
static void map_scene(Mm5Machine *m, int wily)
{
    uint8_t x;
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_clear_state(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    map_palette(m, wily ? 0x12u : 0u);
    R(0x10) = 0u;
    R(0x23) = wily ? 0u : 1u;
    x = mm5_draw_screen(m);
    if (wily) { map_sprites(m, 0x20u, 0x18u); }
    mm5_render_on(m);
    mm5_wait(m, 1u);
    if (!wily) {
        mm5_music(m, 0x0Fu, x);
        mm5_fade_in(m);
    } else {
        mm5_fade_in(m);
    }
    mm5_castle_wily_rest(m, wily, 0xF0u);
}

/* $1792FD on (wily) or $1792A2 on: the music (Wily's), the blink, the map's
 * sprites, the path. */
void mm5_castle_wily_rest(Mm5Machine *m, int wily, uint8_t x0)
{
    uint8_t x, y;
    if (wily) { mm5_music(m, 0x10u, x0); }
    blink(m, x0);
    R(0x26) = R(0x6C) = wily ? 0x0Cu : 8u;
    R(0x9F) = wily ? 0x38u : 0x20u;
    map_sprites(m, wily ? 0x20u : 0u, R(0x9F));
    x = R(0x9F);
    x = path_walked(m, wily ? (uint8_t)((R(0x6F) >> 4) & 0x0Fu) : (uint8_t)(R(0x6F) & 0x0Fu),
                    wily ? 4u : 0u, x);
    walker_at(m);
    y = (uint8_t)(R(0x6C) << 1);
    walker_frames(m, 0x3Cu, x, y);
    path_next(m, &x, &y);
    walker_frames(m, 0xB4u, x, y);
}

void mm5_castle_map(Mm5Machine *m)
{
    if (m->castle > 0) {                               /* (the knob: tools/mm5_knobs.lua's, at $179272) */
        int n = m->castle;
        m->castle = 0;
        if (n >= 9) {                                  /* 9: the ending: castle stage 1, then state $23 */
            R(0x6F) = 0u;                              /* (mm5_game.c, at $DEAC) */
            m->ending_knob = 1;
            map_scene(m, 0);
            return;
        }
        if (n <= 4) {
            R(0x6F) = (uint8_t)((1u << (n - 1)) - 1u);
        } else {
            R(0x6F) = (uint8_t)(0x0Fu | (((1u << (n - 5)) - 1u) << 4));
            map_scene(m, 1);
            return;
        }
    }
    map_scene(m, 0);
}

void mm5_castle_wily_map(Mm5Machine *m) { map_scene(m, 1); }

/* ---- Proto Man's castle falls ($179331) ------------------------------------------ */

/* $1796BB: colours $0610-$0617 (and $0630-) from $9856. */
static void pal8(Mm5Machine *m)
{
    int y;
    for (y = 7; y >= 0; --y) { R(0x0610u + (unsigned)y) = R(0x0630u + (unsigned)y) = RD(0x9856u + (unsigned)y); }
}

/* $179754: a frames of the objects drawn ($9D, $0572 cleared each); Y kept. */
static uint8_t frames_objs(Mm5Machine *m, uint8_t a, uint8_t y)
{
    uint8_t yy = y;
    R(0x0B) = y;
    R(0x0A) = a;
    do {
        R(0x9D) = 0u;
        R(0x0572) = 0u;
        yy = mm5_objects_frame(m, yy);
    } while (--R(0x0A) != 0u);
    return R(0x0B);
}

/* $179769: the text's next byte (Y on; a wrap: $11 up). */
static uint8_t text_next(Mm5Machine *m, uint8_t y)
{
    if (++y == 0u) { ++R(0x11); }
    return y;
}

/* $1796DB: text y ($9B7A/$9B7D) typed at $28E4 a letter every 8 frames
 * ($FE: the next line, $40 on; $DE: two bytes; 0: a space; $FF: the end);
 * returns the Y it leaves (the end's index). */
static uint8_t typer(Mm5Machine *m, uint8_t y)
{
    uint16_t p;
    R(0x0780) = R(0x0C) = 0x28u;
    R(0x0781) = R(0x0D) = 0xE4u;
    R(0x08) = RD(0x9B7Au + y);
    R(0x09) = RD(0x9B7Du + y);
    p = (uint16_t)(R(0x08) | (R(0x09) << 8));
    y = 0u;
    for (;;) {
        uint8_t a = RD((uint16_t)(p + y)), x = 0u;
        if (a == 0xFFu) { return y; }
        if (a == 0xFEu) {
            unsigned v;
            y = text_next(m, y);
            v = (unsigned)R(0x0D) + 0x40u;
            R(0x0D) = (uint8_t)v;
            R(0x0781) = R(0x0D);
            R(0x0C) = (uint8_t)(R(0x0C) + (v > 0xFFu));
            R(0x0780) = R(0x0C);
            continue;
        }
        if (a == 0u) {
            R(0x0782) = 0u;
            y = text_next(m, y);
        } else {
            R(0x0783) = a;
            y = text_next(m, y);
            if (RD((uint16_t)(p + y)) == 0xDEu) {
                R(0x0784) = 0xDEu;
                y = text_next(m, y);
                ++x;
            }
            R(0x0782) = x;
            R(0x0784u + x) = 0xFFu;
            R(0x19) = 0xFFu;
            y = frames_objs(m, 8u, y);
        }
        R(0x0781) = (uint8_t)(R(0x0781) + R(0x0782) + 1u);
    }
}

/* $17976F: the text's lines cleared (the queue from $98DA). */
static void text_clear(Mm5Machine *m)
{
    int y;
    for (y = 0x5B; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x98DAu + (unsigned)y); }
    R(0x19) = 0xFFu;
    mm5_wait(m, 1u);
    R(0x0780) = 0x29u;
    R(0x0781) = 0xA4u;
    R(0x079E) = 0x29u;
    R(0x079F) = 0xE4u;
    R(0x07BC) = 0x2Au;
    R(0x07BD) = 0x24u;
    --R(0x19);
    mm5_wait(m, 1u);
}

/* $1EDB23: screen $23 into nametable $10 a row a frame ($1EDA47, $1E). */
static void draw_rows(Mm5Machine *m)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    R(0x1E) = 0x80u;
    do {
        uint8_t t = R(0x10);
        mm5_rows_special(m);
        R(0x10) = t;
        mm5_wait(m, 1u);
    } while (R(0x1E) != 0u);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm5_bankswitch(m);
}

/* $1795B6 / $1795BD: a frame of the objects ($9D, $0572 cleared first, or
 * not), the rumble (sound $19) every 16th ($48). */
static uint8_t g_fy;
static void step_raw(Mm5Machine *m, uint8_t x)
{
    g_fy = mm5_objects_frame(m, g_fy);
    x = (R(0x9D) & 1u) ? 0xFFu : 0x18u;                /* (the X $DF5E leaves: its loops' end by the order) */
    if ((++R(0x48) & 0x0Fu) == 0u) { mm5_sfx(m, 0x19u, x); }
}

static void step(Mm5Machine *m, uint8_t x)
{
    R(0x9D) = 0u;
    R(0x0572) = 0u;
    step_raw(m, x);
}

/* $1795CE: a steps. */
static void steps(Mm5Machine *m, uint8_t a, uint8_t x)
{
    R(0x0F) = a;
    do { step(m, x); } while (--R(0x0F) != 0u);
}

/* $1795D8: the colours darkened by $0E, then $0E + $0D..., four times. */
static void fade(Mm5Machine *m, uint8_t x)
{
    R(0x0C) = 4u;
    do {
        int y;
        for (y = 0x1F; y >= 0; --y) {
            uint8_t a = R(0x0620u + (unsigned)y);
            R(0x0600u + (unsigned)y) = a < R(0x0E) ? 0x0Fu : (uint8_t)(a - R(0x0E));
        }
        R(0x18) = 0xFFu;
        steps(m, 4u, x);
        R(0x0E) = (uint8_t)(R(0x0E) + R(0x0D));
    } while (--R(0x0C) != 0u);
}

/* $17959D: slots 1 and 2 (Mega Man and Proto Man in the saucer) kept
 * with slot 3's. */
static void ride_along(Mm5Machine *m)
{
    R(0x0331) = R(0x0332) = R(0x0333);
    R(0x037A) = (uint8_t)(R(0x037B) + 4u);
    R(0x0379) = (uint8_t)(R(0x037A) + 0x10u);
}

void mm5_castle_fall(Mm5Machine *m)
{
    uint8_t y;
    pal8(m);
    R(0x18) = 0xFFu;
    R(0x0378) = 0xB4u;
    R(0x0330) = 0x38u;
    mm5_clear_slots(m);
    g_fy = mm5_objects_frame(m, 0u);
    R(0x05F2) = 0u;
    R(0x2D) = R(0x2E) = R(0x2F) = 0u;
    R(0xA9) = 0x0Fu;
    mm5_fade_out(m);
    mm5_mirroring(m, 1u);
    R(0x23) = 6u;
    R(0x10) = 0x28u;
    draw_rows(m);
    R(0xFD) = 2u;
    R(0xEA) = 0xC2u;
    R(0xEB) = 0xC0u;
    R(0x0601) = 0x20u;
    pal8(m);
    R(0x18) = 0xFFu;
    (void)typer(m, 0u);
    for (y = 2u; y != 0u; --y) {
        mm5_spawn_at(m, 0u, y, RD(0x98D5u + y));
        R(0x0528u + y) = 0u;
        R(0x0300u + y) = 0x6Du;
        R(0x0330u + y) = 0xC0u;
        R(0x0378u + y) = RD(0x98D7u + y);
        R(0x03A8u + y) = 0x80u;
        R(0x03C0u + y) = 0u;
        R(0x03D8u + y) = 0x50u;
        R(0x03F0u + y) = 0u;
    }
    {
        uint8_t k, ty = 0u;
        for (k = 1u; k != 4u; ++k) {
            (void)frames_objs(m, 0x3Cu, ty);
            text_clear(m);
            if (k != 3u) { ty = typer(m, k); }
        }
    }
    R(0x0601) = 0x0Fu;
    R(0x18) = 0xFFu;
    mm5_wait(m, 1u);
    map_palette(m, 0x12u);
    R(0xEC) = 0u;
    pal8(m);
    R(0x10) = 0x20u;
    R(0x23) = 0u;
    draw_rows(m);
    do {                                               /* $179400: off to the left, up */
        mm5_move_up_alt(m, 1u);
        mm5_move_left(m, 1u);
        R(0x037A) = (uint8_t)(R(0x0379) - 0x10u);
        R(0x0332) = R(0x0331);
        step(m, 1u);
    } while (R(0x0332) != 0x80u);
    R(0x0379) = 0x68u;
    R(0x037A) = 0x58u;
    mm5_spawn_at(m, 1u, 3u, 0x5Du);                    /* the saucer */
    R(0x0303) = 0x6Du;
    R(0x037B) = 0u;
    R(0x03DB) = 0u;
    R(0x03D9) = R(0x03DA) = 0u;
    R(0x03F3) = 3u;
    R(0x03F1) = R(0x03F2) = 3u;
    g_fy = 3u;
    do {                                               /* $179452 */
        mm5_move_down_alt(m, 3u);
        if (0x54u < R(0x0378u + g_fy)) { R(0x0378u + g_fy) = 0x54u; }
        step(m, 3u);
    } while (R(0x037B) != 0x54u);
    steps(m, 0x3Cu, 3u);
    do {                                               /* $179470 */
        uint8_t x;
        for (x = 3u; x != 0u; --x) { mm5_move_up_alt(m, x); }
        step(m, 0u);
    } while (R(0x0391) == 0u);
    steps(m, 0x78u, 0u);
    R(0x0E) = 0x10u;
    R(0x0D) = 0x10u;
    fade(m, 0u);
    R(0x0379) = 0xF8u;
    R(0x037A) = 0xE8u;
    R(0x037B) = 0xE4u;
    R(0x0391) = R(0x0392) = R(0x0393) = 0u;
    R(0x0300) = 0u;
    R(0x0E) = 0x30u;
    R(0x0D) = 0xF0u;
    fade(m, 0u);
    do {                                               /* $1794B6 */
        uint8_t x;
        for (x = 3u; x != 0u; --x) { mm5_move_up_alt(m, x); }
        step(m, 0u);
    } while (R(0x037B) != 0x63u);
    steps(m, 0x78u, 0u);
    R(0x03F3) = 1u;
    do {                                               /* $1794D2 */
        mm5_move_up_alt(m, 3u);
        step(m, 3u);
    } while (R(0x037B) != 0x53u);
    R(0x0F) = 0xB4u;
    do { step_raw(m, 3u); } while (--R(0x0F) != 0u);
    R(0x0541) = 0u;
    do {                                               /* $1794F1 */
        mm5_move_down_alt(m, 3u);
        step(m, 3u);
    } while (R(0x037B) != 0x63u);
    R(0x0469) = 0u;
    R(0x0481) = 0u;
    for (;;) {                                         /* $179508: the saucer's flight ($9935) */
        if (R(0x046B) == 0u) {
            uint8_t k = R(0x0483), a = RD(0x9935u + k);
            if (a == 0u) { break; }
            R(0x046B) = RD(0x9937u + k);
            R(0x0543) = RD(0x9938u + k);
            mm5_speed_dir(m, 3u, RD(0x9936u + k), a);
            R(0x0483) = (uint8_t)(R(0x0483) + 4u);
            if (R(0x0483) == 0x34u) {
                R(0x0301) = R(0x0302) = 0u;
                mm5_anim_set(m, 3u, 0x60u);
                R(0x037B) = (uint8_t)(R(0x037B) + 0x0Cu);
            }
        }
        mm5_move_dir_x(m, 3u);
        mm5_move_dir_y(m, 3u);
        ride_along(m);
        --R(0x046B);
        if ((R(0xFD) | R(0xFA)) != 0u) {
            R(0xFA) = (uint8_t)(R(0xFA) + 2u);
            if (R(0xFA) == 0xF0u) { R(0xFD) = 0u; R(0xFA) = 0u; }
        }
        R(0x9D) = 0u;
        R(0x0571) = R(0x0572) = R(0x0573) = 0u;
        step(m, 3u);
    }
    map_palette(m, 0x12u);                             /* $17958A */
    R(0x18) = 0xFFu;
    map_sprites(m, 0x20u, 0x18u);
    mm5_castle_wily_rest(m, 1, 0x18u);
}
