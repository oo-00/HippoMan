/* mm4_objects.c -- Mega Man 4's object slots and sprite renderer, transcribed
 * from the fixed bank ($DB3A-$DFBD, $F446-$F49B, $FCCF-$FD04).  See
 * mm4_objects.h. */
#include "core/mm4_objects.h"

#include "core/mm4_enemies.h"
#include "core/mm4_physics.h"
#include "core/mm4_weapons.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* The object arrays, 24 slots each (MM5's definitions.asm names them). */
#define O_TYPE    0x0300u
#define O_XLO     0x0330u
#define O_XHI     0x0348u
#define O_YLO     0x0378u
#define O_YHI     0x0390u
#define O_DIR     0x0420u
#define O_HP      0x0450u
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_FLASH   0x05B8u

/* $FCCF: slot Y emptied. */
void mm4_slot_clear(Mm4Machine *m, uint8_t y)
{
    R(0x05A0u + y) = 0u;
    R(O_TYPE + y) = 0u;
    R(O_FLASH + y) = 0u;
    R(0x0450u + y) = 0u;
    R(0x0438u + y) = 0xFFu;
}

/* $F446 (slot X) / $F490 (slot Y): the animation set, from its start. */
void mm4_anim_set(Mm4Machine *m, uint8_t x, uint8_t anim)
{
    R(O_ANIM + x) = anim;
    R(O_FRAME + x) = 0u;
    R(O_TIMER + x) = 0u;
}

/* $F452: slot Y made at slot X's place, facing (bit $40) as X, its
 * variables cleared, animation `anim`.  $F46B: without the place. */
static void spawn_vars(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t anim)
{
    static const uint16_t k_vars[8] = { 0x0468u, 0x0480u, 0x0498u, 0x04B0u, 0x04C8u, 0x04E0u, 0x04F8u, 0x0510u };
    unsigned i;
    R(O_FLAGS + y) = (uint8_t)((R(O_FLAGS + x) & 0x40u) | 0x90u);
    for (i = 0u; i < 8u; ++i) { R(k_vars[i] + y) = 0u; }
    mm4_anim_set(m, y, anim);
}

void mm4_spawn_at(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t anim)
{
    R(O_XLO + y) = R(O_XLO + x);
    R(O_XHI + y) = R(O_XHI + x);
    R(O_YLO + y) = R(O_YLO + x);
    R(O_YHI + y) = R(O_YHI + x);
    spawn_vars(m, x, y, anim);
}

void mm4_spawn_here(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t anim)
{
    spawn_vars(m, x, y, anim);
}

/* ---- the sprite renderer ---------------------------------------------------- */

/* ---- the "no flicker" spill (mm3_video.h) ------------------------------------
 * With mm3_video_nolimit on, the sprites the ROM's emit drops at a full OAM
 * ($97 wrapped to 0) go to m->spill instead: the same emit over locals, so
 * nothing in RAM moves (the ROM's own temporaries keep what they held). */

/* $DF00's bar from line y_line down to $18. */
static void spill_bar(Mm4Machine *m, uint8_t y_line, uint8_t left, uint8_t attr, uint8_t xpos)
{
    if (!mm3_video_nolimit) { return; }
    for (;;) {
        uint8_t y = 4u;
        if (left < 4u) { y = left; left = 0u; } else { left = (uint8_t)(left - 4u); }
        mm3_spill_add(&m->spill, &m->ram[0x200], y_line, (uint8_t)(y | 0x80u), attr, xpos);
        if (y_line == 0x18u) { break; }
        y_line = (uint8_t)(y_line - 8u);
    }
}

/* $DD6E's emit loop from part index n with c ($04) parts to go after this
 * one; $00/$01/$10/$12/$13 as the ROM's loop reads them, $11 a local. */
static void spill_parts(Mm4Machine *m, unsigned p, unsigned off, uint8_t n, uint8_t c)
{
    uint8_t r11 = R(0x11);
    if (!mm3_video_nolimit) { return; }
    for (;;) {
        uint8_t dy, dx, yy, tile, attr;
        unsigned s;
        int hide = 0;
        ++n;
        tile = RD(p + n);
        dy = RD(off + n);
        s = (unsigned)R(0x12) + dy;
        yy = (uint8_t)s;
        if (R(0x00) != 0u) {
            if (s > 0xFFu) { hide = dy < 0xC0u; }
            else if (yy >= 0xF8u || yy >= R(0x00)) { hide = 1; }
        } else if (dy & 0x80u) {
            hide = s <= 0xFFu;
        } else {
            hide = s > 0xFFu;
        }
        if (!hide && R(0x01) == 0x88u) {
            if ((uint8_t)(R(0x038F) + 3u) >= yy) { hide = 1; }
        }
        ++n;
        if (!hide) {
            if (R(0xEF) != 0u && R(0xEF) < yy) { r11 = 0x20u; }
            attr = (uint8_t)((RD(p + n) ^ R(0x10)) | r11);
            dx = RD(off + n);
            s = (unsigned)R(0x13) + dx;
            hide = (dx & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu);
            if (m->wide_spawn != 0u) {                 /* WIDE SPAWN: the 16-bit X, as draw_sprites */
                long px = (long)m->wide_sx + (int8_t)dx;
                hide = px < 0L || px > 0xFFL;
            }
            if (!hide) { mm3_spill_add(&m->spill, &m->ram[0x200], yy, tile, attr, (uint8_t)s); }
        }
        if ((int8_t)--c < 0) { return; }
    }
}

/* $DF00: HP bar X (0-2: $0130,x = $80 | the energy's zero-page index). */
static void hp_bar(Mm4Machine *m, uint8_t x)
{
    uint8_t o, y, k;
    if (!(R(0x0130u + x) & 0x80u)) { return; }
    R(0x00) = (uint8_t)(R(0x00B0u + (R(0x0130u + x) & 0x7Fu)) & 0x7Fu);
    R(0x01) = RD(0xDF59u + x);                         /* the bar's palette */
    R(0x02) = RD(0xDF5Cu + x);                         /* ... and X */
    o = R(0x97);
    if (o == 0u) { R(0x97) = o; spill_bar(m, 0x48u, R(0x00), R(0x01), R(0x02)); return; }
    mm4_lag_bar(m, 0u, 7u);                            /* (an NMI in the loop: where the ROM's came, mm4_lag_bar) */
    R(0x03) = 0x48u;
    k = 0u;
    do {
        uint8_t a;
        mm4_lag_bar(m, k, 0u);                         /* $DF21 */
        R(0x0202u + o) = R(0x01);
        mm4_lag_bar(m, k, 1u);
        R(0x0203u + o) = R(0x02);
        mm4_lag_bar(m, k, 2u);
        R(0x0200u + o) = R(0x03);                      /* $DF2D */
        mm4_lag_bar(m, k, 3u);
        y = 4u;
        a = (uint8_t)(R(0x00) - 4u);
        if (R(0x00) < 4u) { y = R(0x00); a = 0u; }
        R(0x00) = a;                                   /* $DF3D */
        mm4_lag_bar(m, k, 4u);
        R(0x0201u + o) = (uint8_t)(y | 0x80u);         /* $DF42 */
        mm4_lag_bar(m, k, 5u);
        o = (uint8_t)(o + 4u);
        if (o == 0u) {
            if (R(0x03) != 0x18u) { spill_bar(m, (uint8_t)(R(0x03) - 8u), R(0x00), R(0x01), R(0x02)); }
            break;
        }
        R(0x03) = (uint8_t)(R(0x03) - 8u);             /* $DF50 */
        mm4_lag_bar(m, k, 6u);
        ++k;
    } while (R(0x03) != 0x10u);
    R(0x97) = o;
}

/* $DF5F: the screen-shake's falling debris (Pharaoh/Drill Man's quake?):
 * $013A frames of 15 sprites at $0200+$3C.. moving with $013B. */
void mm4_debris(Mm4Machine *m)
{
    int x, y;
    if (R(0x013A) == 0u) { return; }
    --R(0x013A);
    if ((R(0x013A) & 7u) == 0u) { mm4_sfx(m, 0x18u); }
    for (x = 0x74, y = 0x3A; x >= 0; x -= 4, y -= 2) {
        if (R(0x0145) < 0x10u) {
            R(0x0201u + (unsigned)x) = 0x99u;
            R(0x0202u + (unsigned)x) = 0x00u;
        } else {
            R(0x0201u + (unsigned)x) = 0xFFu;
            R(0x0202u + (unsigned)x) = 0x03u;
        }
        R(0x0203u + (unsigned)x) = (uint8_t)(RD(0xDFBFu + (unsigned)y) - R(0x013B));
        R(0x0200u + (unsigned)x) = (uint8_t)(RD(0xDFBEu + (unsigned)y) + R(0x013B));
    }
    R(0x013B) = (uint8_t)(R(0x013B) + 4u);
    R(0x97) = 0x78u;
}

/* $DE4A / $DE72: the boss's hit flash on palettes 1-2 and the sprites'
 * ($0604-$060F, $0618-$061F): back from the fade copy, or white. */
static void flash_restore(Mm4Machine *m)
{
    unsigned y;
    for (y = 3u; y != 0u; --y) {
        R(0x0604u + y) = R(0x0624u + y);
        R(0x0608u + y) = R(0x0628u + y);
        R(0x060Cu + y) = R(0x062Cu + y);
        R(0x0618u + y) = R(0x0638u + y);
        R(0x061Cu + y) = R(0x063Cu + y);
    }
    R(0x18) = 0xFFu;
}

static void flash_white(Mm4Machine *m)
{
    unsigned y;
    for (y = 3u; y != 0u; --y) {
        R(0x0604u + y) = 0x20u;
        R(0x0608u + y) = 0x20u;
        R(0x060Cu + y) = 0x20u;
        R(0x0618u + y) = 0x20u;
        R(0x061Cu + y) = 0x20u;
    }
    R(0x18) = 0xFFu;
}

static void draw_frame(Mm4Machine *m, uint8_t x);

/* $DE8D: a flashing object that is its palette ($24/$2B/$52): the sprite
 * palettes from Y down, A entries, white or back; then the frame drawn. */
static void flash_palette(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t n)
{
    R(0x03) = n;
    if ((R(O_FLASH + x) >> 1) & 1u) {           /* LSR LSR: bit 1 in the carry */
        for (;;) {
            R(0x0600u + y) = 0x20u;
            for (;;) {
                --y;
                if (--R(0x03) == 0u) { goto white_done; }
                if ((R(0x03) & 3u) != 0u) { break; }
            }
        }
white_done:
        for (y = 3u; y != 0u; --y) {
            R(0x0618u + y) = 0x20u;
            R(0x061Cu + y) = 0x20u;
        }
    } else {
        for (;;) {
            R(0x0600u + y) = R(0x0620u + y);
            for (;;) {
                --y;
                if (--R(0x03) == 0u) { goto back_done; }
                if ((R(0x03) & 3u) != 0u) { break; }
            }
        }
back_done:
        for (y = 3u; y != 0u; --y) {
            R(0x0618u + y) = R(0x0638u + y);
            R(0x061Cu + y) = R(0x063Cu + y);
        }
    }
    R(0x18) = 0xFFu;
    draw_frame(m, x);
}

/* $DD6E: the frame's sprites (A = the frame id from the animation, $02 bit
 * 7 = the bank half) into OAM from $97: tile, Y from $12, attributes
 * (facing $10, behind-BG $11 / below $EF), X from $13, each clipped. */
static void draw_sprites(Mm4Machine *m, uint8_t x, uint8_t frame)
{
    unsigned p, off, o;
    uint8_t n, pos;
    if (R(0x02) & 0x80u) {
        R(0x02) = RD(0xB900u + frame);
        R(0x03) = RD(0xBB00u + frame);
    } else {
        R(0x02) = RD(0xB800u + frame);
        R(0x03) = RD(0xBA00u + frame);
    }
    p = (unsigned)R(0x02) | ((unsigned)R(0x03) << 8);
    R(0x00) = 0u;
    R(0x01) = R(O_TYPE + x);
    if (R(0x01) == 0x0Bu) { R(0x00) = R(0x0468u + x); }   /* a clip line (the drill's?) */
    R(0x04) = RD(p);
    pos = (uint8_t)(RD(p + 1u) + R(0x11));
    R(0x11) = (uint8_t)(R(O_FLAGS + x) & 0x20u);
    off = ((unsigned)RD(0xBC00u + pos) | ((unsigned)RD(0xBD00u + pos) << 8));
    off = (off - 2u) & 0xFFFFu;
    R(0x05) = (uint8_t)off;
    R(0x06) = (uint8_t)(off >> 8);
    o = R(0x97);
    if (o == 0u) { spill_parts(m, p, off, 1u, R(0x04)); return; }
    n = 1u;                                            /* Y: the offsets index from 2 */
    for (;;) {
        uint8_t dy, dx, yy, a;
        int hide = 0;
        ++n;
        R(0x0201u + o) = RD(p + n);
        dy = RD(off + n);
        if (R(0x00) != 0u) {
            unsigned s = (unsigned)R(0x12) + dy;
            yy = (uint8_t)s;
            R(0x0200u + o) = yy;
            if (s > 0xFFu) { hide = dy < 0xC0u; }
            else if (yy >= 0xF8u || yy >= R(0x00)) { hide = 1; }
        } else {
            unsigned s = (unsigned)R(0x12) + dy;
            yy = (uint8_t)s;
            R(0x0200u + o) = yy;
            if (dy & 0x80u) { hide = s <= 0xFFu; }     /* up past the top */
            else { hide = s > 0xFFu; }                 /* down past the bottom */
        }
        if (!hide && R(0x01) == 0x88u) {               /* clipped under slot 23's Y + 3 */
            if ((uint8_t)(R(0x038F) + 3u) >= R(0x0200u + o)) { hide = 1; }
        }
        if (hide) {
            ++n;
            R(0x0200u + o) = 0xF8u;
        } else {
            ++n;
            if (R(0xEF) != 0u && R(0xEF) < R(0x0200u + o)) { R(0x11) = 0x20u; }
            R(0x0202u + o) = (uint8_t)((RD(p + n) ^ R(0x10)) | R(0x11));
            dx = RD(off + n);
            {
                unsigned s = (unsigned)R(0x13) + dx;
                R(0x0203u + o) = (uint8_t)s;
                if (m->wide_spawn != 0u) {             /* WIDE SPAWN: the 16-bit X (a wing object's pieces clipped) */
                    long px = (long)m->wide_sx + (int8_t)dx;
                    hide = px < 0L || px > 0xFFL;
                } else if (dx & 0x80u) { hide = s <= 0xFFu; }
                else { hide = s > 0xFFu; }
            }
            if (hide) {
                R(0x0200u + o) = 0xF8u;
            } else {
                o = (o + 4u) & 0xFFu;
                R(0x97) = (uint8_t)o;
                mm4_lag_oam(m);
                if (o == 0u) {
                    if ((int8_t)(R(0x04) - 1u) >= 0) { spill_parts(m, p, off, n, (uint8_t)(R(0x04) - 1u)); }
                    return;
                }
            }
        }
        a = R(0x04);
        R(0x04) = (uint8_t)(a - 1u);
        if ((int8_t)R(0x04) < 0) { return; }
    }
}

/* $DD30: the animation's current frame id: 0 ends the object; else drawn. */
static void draw_frame(Mm4Machine *m, uint8_t x)
{
    unsigned p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
    uint8_t f = RD(p + (uint8_t)((R(O_FRAME + x) & 0x7Fu) + 2u));
    if (f == 0u) {
        R(0x05A0u + x) = 0u;
        R(O_TYPE + x) = 0u;
        R(0x0438u + x) = 0xFFu;
        return;
    }
    draw_sprites(m, x, f);
}

/* $DC67: the object's sprite bank ($DFFA by type), its animation stepped,
 * then drawn (or its hit flash). */
static void draw_object(Mm4Machine *m, uint8_t x)
{
    uint8_t bank = RD(0xDFFAu + R(O_TYPE + x)), y, a;
    unsigned p;
    if (bank != R(0xF6)) {
        R(0xF6) = bank;
        R(0xF5) = (uint8_t)(bank - 1u);
        mm4_bankswitch(m);
    }
    R(0x10) = (uint8_t)(R(O_FLAGS + x) & 0x40u);
    R(0x11) = R(0x10) ? 1u : 0u;
    y = R(O_ANIM + x);
    if (y == 0u) { return; }
    R(0x00) = RD(0xBE00u + y);
    R(0x01) = RD(0xBF00u + y);
    p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
    R(0x02) = RD(p);
    R(0x03) = (uint8_t)(R(0x02) & 0x7Fu);
    if (R(0x6B) == 0u) {                               /* not frozen: the flash timer, the animation */
        if (R(O_FLASH + x) != 0u) {
            --R(O_FLASH + x);
            if ((R(O_FLASH + x) & 0x7Fu) == 0u) { R(O_FLASH + x) = 0u; }
        }
        if (!(R(O_FLASH + x) & 0x80u)) {
            a = (uint8_t)(R(O_TIMER + x) & 0x7Fu);
            ++R(O_TIMER + x);
            if (a == RD(p + 1u)) {
                R(O_TIMER + x) = (uint8_t)(R(O_TIMER + x) & 0x80u);
                a = (uint8_t)(R(O_FRAME + x) & 0x7Fu);
                ++R(O_FRAME + x);
                if (a == R(0x03)) { R(O_FRAME + x) = 0u; }
            }
        }
    }
    if (!(R(O_FLAGS + x) & 0x80u)) { return; }         /* off screen: stepped, not drawn */
    if (x == R(0x0146) && (R(0x0132) & 0x80u)) {       /* the boss: its flash on the palettes */
        flash_restore(m);
        a = R(O_FLASH + x);
        if (a != 0u && !(a & 0x80u) && ((a >> 1) & 1u)) {
            uint8_t s = R(0x22), f = RD(0xDD5Eu + s);
            if (f != 0u && (s != 0x0Eu || R(0xF9) != 0x0Bu)) {
                draw_sprites(m, x, f);                /* a white frame of its own ($DD6E) */
                return;
            }
            flash_white(m);
        }
        draw_frame(m, x);
        return;
    }
    a = R(O_FLASH + x);
    if (a != 0u && !(a & 0x80u)) {
        uint8_t t = R(O_TYPE + x);
        if (t == 0x24u) { flash_palette(m, x, 0x03u, 0x03u); return; }
        if (t == 0x2Bu) { flash_palette(m, x, 0x0Bu, 0x07u); return; }
        if (t == 0x52u) { flash_palette(m, x, 0x0Fu, 0x07u); return; }
        if ((a >> 1) & 1u) { return; }                 /* flashing (LSR LSR BCS: bit 1): not drawn */
    }
    draw_frame(m, x);
}

/* $DB72: one slot: on screen (its X against the camera, $0528 bit 4 the
 * screen-relative ones), or off it (gone, unless kept). */
static void render_slot(Mm4Machine *m, uint8_t x)
{
    uint8_t flags = R(O_FLAGS + x);
    if (!(flags & 0x10u)) {                           /* $DC50: at its own screen place */
        R(0x13) = R(O_XLO + x);
        m->wide_sx = R(0x13);
        R(0x12) = R(O_YLO + x);
        R(O_FLAGS + x) = (uint8_t)(flags | 0x80u);
        if (flags & 0x04u) { return; }
        draw_object(m, x);
        return;
    }
    {
        uint8_t lo = R(O_XLO + x), c, hi;
        unsigned d = (unsigned)lo - R(0xFC);
        R(0x13) = (uint8_t)d;
        R(0x00) = (uint8_t)d;
        c = (uint8_t)(d <= 0xFFu);                    /* the SBC's carry: no borrow */
        hi = (uint8_t)(R(O_XHI + x) - R(0xF9) - (c ? 0u : 1u));
        c = (uint8_t)((unsigned)R(O_XHI + x) >= (unsigned)R(0xF9) + (c ? 0u : 1u));
        R(0x01) = hi;
        m->wide_sx = R(0x13);
        if (hi != 0u && m->wide_spawn != 0u) {        /* WIDE SPAWN */
            long wl, wr, rel = ((long)R(O_XHI + x) * 256L + lo) - ((long)R(0xF9) * 256L + R(0xFC));
            mm4_wide_edges(m, &wl, &wr);
            if (rel >= -wl && rel < 256L + wr) {      /* in a wing: on screen, drawn at its 16-bit X */
                m->wide_sx = (int16_t)rel;
                goto on_screen;
            }
            rel += rel < 0L ? wl : -wr;               /* past it: the keep test from the wing's edge */
            R(0x13) = (uint8_t)rel;
            R(0x00) = (uint8_t)rel;
            c = (uint8_t)(rel >= 0L);
            hi = (uint8_t)((unsigned long)rel >> 8);
            R(0x01) = hi;
        }
        if (hi != 0u) {                               /* another screen: near enough to keep? */
            int keep;
            if (!(R(O_FLAGS + x) & 0x08u)) { goto gone; }
            if (!c) { R(0x00) = (uint8_t)((R(0x13) ^ 0xFFu) + 1u); }
            {
                uint8_t t = R(O_TYPE + x);
                if (t >= 0x20u && t < 0x24u) {
                    uint8_t h = R(0x01);
                    if (h & 0x80u) { h = (uint8_t)((h ^ 0xFFu) + 1u); }
                    keep = h < 2u || R(O_DIR + x) != 0u;
                } else {
                    keep = R(0x00) < 0x30u;
                }
            }
            if (!keep) { goto gone; }
            R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) & 0x7Fu);   /* kept, not drawn */
            draw_object(m, x);
            return;
        }
    on_screen:
        if (R(O_YHI + x) != 0u) {                     /* above or below the screen */
            if (x == 0u) {                            /* Mega Man fell: state 7 */
                if (!(R(O_YHI) & 0x80u) && R(0x30) != 7u) {
                    R(0x30) = 7u;
                    R(0xAD) = 0u;
                    mm4_music_x(m, 0xF0u, x);
                    mm4_sfx_x(m, 0x25u, x);
                    R(0x0133) = 0x2Cu;
                    R(0x0134) = 0x01u;
                }
                R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) & 0x7Fu);
                draw_object(m, x);
                return;
            }
            if (R(O_YHI + x) & 0x80u) {
                R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) & 0x7Fu);
                draw_object(m, x);
                return;
            }
            goto gone;
        }
        R(0x12) = R(O_YLO + x);                       /* $DC55: on screen */
        R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) | 0x80u);
        if (R(O_FLAGS + x) & 0x04u) { return; }
        draw_object(m, x);
        return;
    }
gone:
    {
        uint8_t t = R(O_TYPE + x), a = R(O_ANIM + x);
        if (a == 0x55u || a == 0x71u || t == 0x26u || t == 0x96u || t == 0x99u || t == 0xBBu ||
            t == 0xBCu || t == 0x4Du) {
            R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) & 0x7Fu);
            draw_object(m, x);
            return;
        }
        mm4_slot_clear(m, x);
    }
}

/* $DB3A: the frame's sprites -- the debris, then the slots, forwards with
 * the HP bars first on even frames ($95), backwards with them last on odd
 * ones (the flicker's order). */
void mm4_draw_sprites(Mm4Machine *m)
{
    mm3_spill_reset(&m->spill);                        /* (host-only) */
    mm4_lag_oam(m);                                    /* (an NMI in the draw: where $96/$97 say) */
    mm4_debris(m);
    mm4_lag_oam(m);
    ++R(0x95);
    if (!(R(0x95) & 1u)) {
        unsigned b;
        for (b = 0u; b < 3u; ++b) { R(0x10) = (uint8_t)b; hp_bar(m, (uint8_t)b); mm4_lag_oam(m); }
        R(0x10) = 3u;
        for (R(0x96) = 0u; R(0x96) != 0x18u; ++R(0x96)) {
            mm4_lag_oam(m);
            if (R(O_TYPE + R(0x96)) != 0u) { render_slot(m, R(0x96)); }
        }
    } else {
        int b;
        for (R(0x96) = 0x17u; !(R(0x96) & 0x80u); --R(0x96)) {
            mm4_lag_oam(m);
            if (R(O_TYPE + R(0x96)) != 0u) { render_slot(m, R(0x96)); }
        }
        mm4_lag_oam(m);
        for (b = 2; b >= 0; --b) { R(0x10) = (uint8_t)b; hp_bar(m, (uint8_t)b); mm4_lag_oam(m); }
        R(0x10) = 0xFFu;
    }
    mm4_lag_oam(m);
}

/* $FCE3 / $FCE7: sprites from $97 (4) hidden, drawn, and a frame waited
 * with $9A = 0 (the NMI's full uploads), the banks kept. */
void mm4_frame_sprites(Mm4Machine *m, int from4)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    if (from4) { R(0x97) = 4u; }
    mm4_clear_oam(m);
    mm4_lag(m, MM4_LAG_DRAW, 0xFEu);                   /* an NMI before: taken as the draw begins */
    mm4_draw_sprites(m);
    R(0x9A) = 0u;
    mm4_thread_wait(m);
    ++R(0x9A);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm4_bankswitch(m);
}

/* ---- the object engine (bank $3A $8003) ---------------------------------------------- */

/* $8243: Mega Man dead on screen (spikes, crushed, energy out): the music
 * off, his sound, hidden, state 7 for 300 frames, 16 pieces flying out
 * (routine $2E, speeds $83D3-$840F) into the free slots. */
static void player_die(Mm4Machine *m, uint8_t x)
{
    R(0xAD) = 0u;
    mm4_music_x(m, 0xF0u, x);
    mm4_sfx_x(m, 0x25u, x);
    R(O_FLAGS) |= 0x04u;
    R(0x30) = 7u;
    R(0x0133) = 0x2Cu;
    R(0x0134) = 0x01u;
    R(0x10) = x;
    R(0x11) = 0x0Fu;
    for (;;) {
        uint8_t y, k;
        if (mm4_free_slot_y4(m, &y)) { break; }
        mm4_spawn_at(m, 0u, y, 0x19u);
        R(O_TYPE + y) = 0x2Eu;
        R(0x0408u + y) = 0u;
        k = R(0x11);
        R(0x03A8u + y) = RD(0x83D3u + k);
        R(0x03C0u + y) = RD(0x83E3u + k);
        R(0x03D8u + y) = RD(0x83F3u + k);
        R(0x03F0u + y) = RD(0x8403u + k);
        if ((int8_t)--R(0x11) < 0) { break; }
    }
}

/* $FA82: slot x's box ($FADC/$FB1C by its size $0408) plus the shot's
 * ($E6/$E7) against the shot's place ($00-$02); carry = apart. */
static int shot_apart(Mm4Machine *m, uint8_t x)
{
    uint8_t t = (uint8_t)(R(0x0408u + x) & 0x3Fu), a;
    unsigned lo, hi;
    R(0xE6) = (uint8_t)(RD(0xFADCu + t) + R(0xE6));
    R(0xE7) = (uint8_t)(RD(0xFB1Cu + t) + R(0xE7));
    lo = (unsigned)R(0x00) - R(O_XLO + x);
    hi = (unsigned)R(0x01) - R(O_XHI + x) - ((lo >> 8) & 1u);
    a = (uint8_t)lo;
    if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    a = mm4_wide_cap(m, lo, hi, a);                    /* WIDE SPAWN */
    if (a >= R(0xE7)) { return 1; }
    lo = (unsigned)R(0x02) - R(O_YLO + x);
    a = (uint8_t)lo;
    if (lo > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return a >= R(0xE6);
}

/* $FA34: Mega Man's shots (slots $FABE,$A0 down to 1) against slot x;
 * carry clear and $10 the shot when one hits it. */
int mm4_shot_hits(Mm4Machine *m, uint8_t x)
{
    uint8_t n = RD(0xFABEu + R(0xA0));
    if (n == 0u) { return 1; }
    for (R(0x10) = n; R(0x10) != 0u; --R(0x10)) {
        uint8_t y = R(0x10), k;
        if (R(O_TYPE + y) == 0u || !(R(O_FLAGS + y) & 0x80u) || R(O_TYPE + y) == 3u) { continue; }
        if (!(R(O_FLAGS + x) & 0x80u) || (R(O_FLAGS + x) & 0x04u)) { continue; }
        R(0x00) = R(O_XLO + y);
        R(0x01) = R(O_XHI + y);
        R(0x02) = R(O_YLO + y);
        k = (uint8_t)(R(0x0408u + y) << 1);
        R(0xE6) = RD(0xFACEu + k);
        R(0xE7) = RD(0xFACFu + k);
        if (!shot_apart(m, x)) { return 0; }
    }
    return 1;
}

/* $81CC: Mega Man touched by slot x: hurt (state 6, the old state kept
 * in $0468, knocked back by probe set $0480) by its damage ($8413), the
 * hit's flash (slot 5, animation $12) where it touched; or dead. */
void mm4_player_touched(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a, d;
    if (R(O_ANIM) == 0x27u) { return; }
    y = R(O_TYPE + x);
    d = RD(0x8413u + y);
    if (d == 0u) { return; }
    R(0xAD) = 0u;
    a = (uint8_t)(R(0xB0) & 0x1Fu);
    if (a <= d) {                                      /* $823F: out of energy */
        R(0xB0) = 0u;
        player_die(m, x);
        return;
    }
    R(0xB0) = (uint8_t)((a - d) | 0x80u);
    mm4_sfx_x(m, 0x24u, x);
    a = R(0x30);
    R(0x0468) = a;
    R(0x0F) = x;
    R(0x0480) = 0u;
    if (a == 2u) { R(0x0480) = 4u; }
    R(0x30) = 6u;
    mm4_fall_speed(m, 0u);
    mm4_anim_set(m, 0u, R(0x0468) == 4u ? 0x2Bu : 0x11u);
    R(0x32) = 0u;
    R(0x33) = 0u;
    if (R(0x0305) != 0u || R(0x0468) == 4u) { return; }
    mm4_spawn_at(m, x, 5u, 0x12u);
    R(O_TYPE + 5u) = 1u;
}

/* $82A4: slot x hit by Mega Man's shot $10 for $12 of damage (the weapon's
 * table): the shot gone (a charged one goes on through what it kills), the
 * hit's sound, the energy down ($0450) and the flash; the boss's bar ($BF);
 * killed, its death's type ($84E3) or the explosion ($9D). */
static void enemy_hurt(Mm4Machine *m, uint8_t x);

static void enemy_hit(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(0x10), a;
    if (R(O_ANIM + y) == 0x4Au) {                      /* the Dust Crusher: set off to break up */
        if (R(O_FRAME + y) != 0u) { return; }
        R(O_FRAME + y) = 1u;
        enemy_hurt(m, x);
        return;
    }
    a = R(0xA0);                                       /* $82B9 */
    if (a == 9u) {                                     /* the Drill Bomb bursts on it */
        if (R(O_ANIM + y) != 0x62u) {
            mm4_spawn_at(m, x, y, 0x62u);
            mm4_slot_clear(m, y);
            R(O_TYPE + y) = 0x3Bu;
            R(0x0468u + y) = 0u;
            R(0x0480u + y) = 0u;
            R(0x0408u + y) = 3u;
        }
    }
    if (a == 8u || a == 9u || R(O_TYPE + y) == 0x0Bu) {   /* $82E2: through, once a flash */
        if (R(O_FLASH + x) != 0u) { return; }
        enemy_hurt(m, x);
        return;
    }
    a = R(O_ANIM + y);
    if (a == 0x20u || a == 0x23u || a == 0x49u) {      /* $82FE: a charged shot */
        unsigned t = (unsigned)R(0x12) << 1;
        R(0x12) = (uint8_t)(t + R(0x12) + (t >> 8));   /* ASL, ADC with its carry */
        if (R(O_HP + x) < R(0x12)) { enemy_hurt(m, x); return; }
    }
    mm4_slot_clear(m, y);                              /* $830C */
    enemy_hurt(m, x);
}

/* $830F: slot x hurt by $12: the sound, its energy, the flash, the boss's
 * bar; killed, its death. */
static void enemy_hurt(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a;
    mm4_sfx_x(m, 0x26u, x);
    if (x == R(0x0146) && (R(0x0132) & 0x80u)) {
        a = R(O_FLASH + x);
        if (a != 0u && (!(a & 0x80u) || a >= 0x83u)) { return; }
    }
    a = R(O_HP + x);                                   /* $832A */
    R(O_HP + x) = a >= R(0x12) ? (uint8_t)(a - R(0x12)) : 0u;
    if (R(0x22) == 0x0Bu && R(0xF9) == 0x13u && R(O_HP + x) <= 2u) { R(O_HP + x) = 2u; }
    R(O_FLASH + x) = (uint8_t)((R(O_FLASH + x) & 0x80u) | 8u);
    if (x == R(0x0146) && (R(0x0132) & 0x80u)) {
        R(0xBF) = R(O_HP + x);
        R(O_FLASH + x) = (uint8_t)((R(O_FLASH + x) & 0x80u) | 0x30u);
        if (R(O_TYPE + x) == 0x9Eu) { R(0xBF) = (uint8_t)(R(O_HP + x) + 0x0Eu); }
    }
    if (R(O_HP + x) != 0u) { return; }                 /* $8382 */
    R(O_FLASH + x) = 0u;
    y = R(O_TYPE + x);
    R(0x05A0u + x) = 0u;                               /* $DC00 */
    R(O_TYPE + x) = 0u;
    R(O_FLASH + x) = 0u;
    R(O_HP + x) = 0u;
    R(0x0438u + x) = 0xFFu;
    R(O_FLAGS + x) &= 0xFDu;
    a = RD(0x84E3u + y);
    if (a != 0u) {
        static const uint16_t k_vars[8] = { 0x0468u, 0x0480u, 0x0498u, 0x04B0u, 0x04C8u, 0x04E0u, 0x04F8u, 0x0510u };
        unsigned i;
        R(O_TYPE + x) = a;
        R(0x0408u + x) = 0u;
        for (i = 0u; i < 8u; ++i) { R(k_vars[i] + x) = 0u; }
        return;
    }
    mm4_anim_set(m, x, 0x19u);                         /* $83BE */
    R(0x0408u + x) = 0u;
    R(O_TYPE + x) = 0x9Du;
    mm4_sfx_x(m, 0x27u, x);
}

/* ---- the routines, by type ($8683/$8753; banks $85B3) ---- */

/* $3A8825 (type 2): Mega Man's shot -- the charged one's speed by its
 * frame, then on; in a $F0 = 4 stage it breaks blocks. */
static void routine_shot(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x20u) {
        uint8_t y = R(O_FRAME + x);
        R(0x03A8u + x) = RD(0x88BDu + y);
        R(0x03C0u + x) = RD(0x88C3u + y);
        if (y == 5u) { mm4_anim_set(m, x, 0x23u); }
    }
    mm4_move_dir_x_free(m, x);
    mm4_shot_blocks(m, x);                             /* $884B (mm4_weapons.c) */
}

/* $3DA8C3 (type $2E): a piece of Mega Man, flying straight; gone off the
 * screen's height. */
static void routine_piece(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    R(0x00) = 0u;
    R(0x01) = 0u;
    s = (unsigned)R(0x03A8u + x) + R(0x0318u + x);
    R(0x0318u + x) = (uint8_t)s;
    if (R(0x03C0u + x) & 0x80u) { R(0x00) = 0xFFu; }
    s = (unsigned)R(0x03C0u + x) + R(O_XLO + x) + (s >> 8);
    R(O_XLO + x) = (uint8_t)s;
    R(O_XHI + x) = (uint8_t)(R(O_XHI + x) + R(0x00) + (s >> 8));
    s = (unsigned)R(0x03D8u + x) + R(0x0360u + x);
    R(0x0360u + x) = (uint8_t)s;
    if (R(0x03F0u + x) & 0x80u) { R(0x01) = 0xFFu; }
    s = (unsigned)R(0x03F0u + x) + R(O_YLO + x) + (s >> 8);
    R(O_YLO + x) = (uint8_t)s;
    R(O_YHI + x) = (uint8_t)(R(O_YHI + x) + R(0x01) + (s >> 8));
    if (R(O_YHI + x) != 0u) { mm4_slot_clear(m, x); }
}

static void run_routine(Mm4Machine *m, uint8_t x, uint16_t addr, int c)
{
    switch (addr) {
    case 0x8823u: case 0x8824u: return;                /* an RTS: nothing to do (type 1: the slide's dust) */
    case 0x8825u: routine_shot(m, x); return;
    default:
        if (addr == 0xA8C3u && R(0xF6) == 0x3Du) { routine_piece(m, x); return; }
        mm4_routine(m, x, addr, c);                    /* mm4_enemies.h */
        return;
    }
}

/* $8097: after slot x's routine (slots 5 up): Mega Man's shots against it,
 * a hit bouncing off or hurting it, and it against Mega Man. */
static void collide(Mm4Machine *m, uint8_t x)
{
    uint8_t y, t;
    if (x < 5u) { return; }
    R(0x11) = R(0xA0);
    if (R(0xA0) == 4u) {                               /* $80DB: the Rain Flush's rain hurts all */
        if (R(0x013A) != 0u && R(0x0145) < 0x10u && R(O_FLASH + x) == 0u) {
            R(0xF6) = (uint8_t)(R(0xA0) | 0x20u);
            mm4_bankswitch(m);
            t = RD(0xB700u + R(O_TYPE + x));
            if (t != 0u) {
                R(0x12) = t;
                enemy_hurt(m, x);
                R(O_FLASH + x) = R(0x013A);
            }
        }
        goto touch;
    }
    if (R(0xA0) == 0x0Cu) {                            /* $80A7: the Flash Stopper holds them */
        R(0x11) = 0u;
        if ((R(0x013C) | R(0x013D)) != 0u && !(R(O_FLAGS + x) & 4u)) {
            R(0xF6) = (uint8_t)(R(0xA0) | 0x20u);
            mm4_bankswitch(m);
            if (RD(0xB700u + R(O_TYPE + x)) != 0u && (R(O_FLASH + x) == 0u || R(O_FLASH + x) == 0x81u)) {
                R(O_FLASH + x) = 0x82u;
            }
        }
    }
    if (!mm4_shot_hits(m, x)) {
        R(0xF6) = (uint8_t)(R(0x11) | 0x20u);          /* the weapon's damage table at $A000 */
        mm4_bankswitch(m);
        t = R(O_TYPE + x);
        if (R(0xA0) == 0x0Du) {                        /* $811F: the Skull Barrier */
            if (((R(0x0408u + x) & 0x40u) | RD(0xB700u + t)) == 0u) {
                if (R(0x0408u + x) & 0x80u) {
                    mm4_slot_clear(m, R(0x10));        /* $8134: the barrier gone, no touch */
                    return;
                }
            } else if (RD(0xB700u + t) & 0x80u) {
                mm4_slot_gone(m, x);                   /* it is killed outright */
                mm4_slot_clear(m, R(0x10));
                return;
            }
        }
        if (((R(0x0408u + x) & 0x40u) | RD(0xB700u + t)) != 0u) {
            R(0x12) = RD(0xB700u + t);
            if (R(0x12) != 0u && (R(0x0408u + x) & 0x40u)) {
                enemy_hit(m, x);                       /* it takes the damage */
                goto touch;
            }
            mm4_sfx_x(m, 0x2Bu, x);                     /* $8162: the shot bounces off */
            if (R(0xA0) != 8u) {
                y = R(0x10);
                if (R(O_TYPE + y) != 0x0Bu && R(O_TYPE + y) != 0x3Bu) {
                    mm4_slot_clear(m, y);
                    if (R(0xA0) != 0x0Du) {
                        R(O_TYPE + y) = 3u;
                        R(O_DIR + y) = (uint8_t)((R(O_DIR + y) ^ 3u) | 8u);
                        R(0x03A8u + y) = 0u;
                        R(0x03D8u + y) = 0u;
                        R(0x03C0u + y) = 4u;
                        R(0x03F0u + y) = 4u;
                        if (R(O_ANIM + y) == 0x20u || R(O_ANIM + y) == 0x23u) { mm4_anim_set(m, y, 0x22u); }
                    }
                }
            }
        }
    }
touch:                                                 /* $81B2 */
    if ((R(0x0408u + x) & 0x80u) && R(0x3C) == 0u && R(0x30) < 6u && !mm4_player_touch(m, x)) {
        mm4_player_touched(m, x);
    }
}

void mm4_objects_run(Mm4Machine *m)
{
    uint8_t x;
    if (R(0x3D) != 0u && R(0x30) < 6u && R(0x3C) == 0u) { player_die(m, 0x3Bu); }   /* spikes (X: the caller's $3B) */
    R(0xEB) = 1u;
    for (x = 1u; x != 0x18u; x = ++R(0xEB)) {
        uint8_t y = R(O_TYPE + x);
        if (y == 0u) { continue; }
        if (!(R(0x05A0u + x) & 0x80u)) {
            R(0x0588u + x) = RD(0x8683u + y);
            R(0x05A0u + x) = RD(0x8753u + y);
        }
        if (!(R(O_FLASH + x) & 0x80u)) {
            uint8_t b = RD(0x85B3u + y);
            int c = b >= R(0xF6);                      /* the CMP $F6's carry, kept by $FF37 */
            R(0x00) = R(0x0588u + x);
            R(0x01) = R(0x05A0u + x);
            if (b != R(0xF6)) {
                R(0xF6) = b;
                mm4_bankswitch(m);
            }
            m->rx = x;
            run_routine(m, x, (uint16_t)(R(0x00) | (R(0x01) << 8)), c);
            if (m->faults) { return; }
            x = m->rx;                                 /* (a routine may leave another X: $3BB578) */
        }
        collide(m, x);
        if (m->faults) { return; }
    }
    /* $805A: Mega Man inside the terrain (crushed) */
    if (R(0x3C) == 0u && R(0x30) < 6u && R(0x22) != 4u) {
        uint8_t y = 0x3Eu;
        R(0x00) = 0xB5u;
        if (R(0x30) == 2u) {
            R(0x00) = 0xB7u;
            y = 0x3Fu;
        }
        if (R(0xF0) != 4u || R(O_YLO) < R(0x00)) {
            mm4_probe_col(m, 0u, y);
            if (R(0x10) & 0x10u) { player_die(m, 0u); }
        }
    }
}
