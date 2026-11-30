/* mm1l_sprites.c -- MM1's sprite renderer, lifted (docs/MM1_LIFT_PLAN.md):
 * 7:D131 _sprites, every object slot's frame into OAM (the slots in turn,
 * backwards on even frames), the score and the energy bars.  Transcribed
 * from the ROM with the lsmmega disassembly's names, cited by
 * bank:address; its tables are bank 6's. */
#include "core/mm1l_stage.h"
#include "core/mm1l_ram.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

#define OAM_Y     0x0204u    /* aoam_y: from sprite 1 */
#define OAM_TILE  0x0205u
#define OAM_ATTR  0x0206u
#define OAM_X     0x0207u

#define Z_STAGE_CLEAR  0xBBu /* zstage_clear_flag */
#define Z_BOSS_INVINC  0x56u /* zboss_invincibility_time */

/* 7:D2F8 _object_frameset_timer: the slot's frame counter ($0440: low
 * nibble the frames shown, high the frame) against the set's header at
 * ($00): its frames' length (low nibble) and last frame (high). */
static void object_frameset_timer(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = RD(R(0x00) | R(0x01) << 8);
    R(0x0F) = (uint8_t)(a & 0x0Fu);
    R(0x11) = (uint8_t)(a & 0xF0u);
    if ((R(A_OBJ_FRAMESET + x) & 0x0Fu) < R(0x0F)) {
        if (++R(A_OBJ_FRAMESET + x) != 0u) { return; }
    }
    a = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
    if (a >= R(0x11)) {
        a = 0u;
    } else {
        a = (uint8_t)(a + 0x10u);
    }
    R(A_OBJ_FRAMESET + x) = a;
}

/* 7:D328 _oam_priority_set: behind the background in Fire Man's lava
 * rooms and Wily 2's water, else in front ($13). */
static void oam_priority_set(Mm1lMachine *m, uint8_t x)
{
    uint8_t scr = R(A_OBJ_SCREEN + x), y = R(A_OBJ_Y + x);
    R(0x13) = 0u;
    if (R(Z_STAGE) == 3u) {
        if (scr >= 8u && scr < 0x0Au && y < 0x69u && y >= 0x4Cu) { R(0x13) = 0x20u; }
    } else if (R(Z_STAGE) == 7u) {
        if ((scr == 0x1Bu || scr == 0x1Cu || scr == 0x1Fu || scr == 0x20u) && y >= 0xB9u) { R(0x13) = 0x20u; }
    }
}

/* ---- the "no flicker" spill (mm3_video.h) ------------------------------------
 * With mm3_video_nolimit on, what the ROM drops at a full OAM (@max: the
 * rest of that object, the slots after it, and on even frames the score
 * and the bars) goes to m->spill instead: the same emit over locals, so
 * nothing in RAM moves -- the slots the ROM did not reach drawn as they
 * stand, their frame timers not stepped (as MM2's spill peeks its shapes). */

static void spill(Mm1lMachine *m, uint8_t y, uint8_t tile, uint8_t attr, uint8_t x)
{
    mm3_spill_add(&m->spill, &m->ram[0x200], y, tile, attr, x);
}

/* The X _draw_object places slot x at: its X less the camera's, 8-bit
 * ($0F) -- with wide spawn 16-bit, so an object in the wings is not drawn
 * at its X's low byte inside the window (its parts in [0, 256) are; the
 * rest are the wings', mm1l_wide.c).  A part at sx + its signed offset is
 * drawn when in [0, 256): with sx 0-$FF that is the ROM's carry test. */
static long object_sx(const Mm1lMachine *m, uint8_t x)
{
    if (m->wide_spawn) {
        return ((long)R(A_OBJ_SCREEN + x) * 256L + R(A_OBJ_X + x)) - ((long)R(Z_SCREEN) * 256L + R(Z_SCREEN_X));
    }
    return (uint8_t)(R(A_OBJ_X + x) - R(Z_SCREEN_X));
}

/* @oam_sprites_common's loop: sprite data p (tile/attr from index y), the
 * coordinates' list c from entry r12, n parts; r10 Y, sx X (object_sx),
 * r11 the flip, r13 the priority. */
static void spill_parts(Mm1lMachine *m, uint16_t p, uint16_t c, uint8_t y, uint8_t r12, uint8_t n,
                        uint8_t r10, long sx, uint8_t r11, uint8_t r13)
{
    for (; n != 0u; --n, ++r12) {
        uint8_t tile = RD(p + y), attr, yy, a, cc;
        unsigned sum;
        ++y;
        attr = (uint8_t)((RD(p + y) ^ r11) | r13);
        ++y;
        yy = RD((uint16_t)(c + r12));
        a = RD(0x833Au + yy);
        sum = (unsigned)a + r10;
        cc = (uint8_t)(sum >> 8);
        if ((a & 0x80u) ? !cc : cc) { continue; }
        {
            uint8_t sy = (uint8_t)sum;
            long px;
            a = r11 ? RD(0x853Au + yy) : RD(0x843Au + yy);
            px = sx + (int8_t)a;
            if (px < 0L || px > 0xFFL) { continue; }
            spill(m, sy, tile, attr, (uint8_t)px);
        }
    }
}

/* _draw_object for slot x, peeked: its frame as it stands. */
static void spill_object(Mm1lMachine *m, uint8_t x)
{
    uint8_t r10, y, a, id, r13 = 0u, scr, oy;
    uint16_t p, c;
    a = R(A_OBJ_Y + x);
    if (a == 0xF8u) { return; }
    r10 = a;
    if (R(A_OBJ_POINTER + x) != 0xFFu) {
        uint8_t sum = (uint8_t)((R(A_OBJ_TIMER + x) >> 4) + R(A_OBJ_POINTER + x));
        p = RD16((uint16_t)(0x8186u + ((unsigned)sum << 1)));
        y = (uint8_t)((R(A_OBJ_FRAMESET + x) >> 4) + 1u);
        id = RD(p + y);
        if (x == 1u && (R(Z_BOSS_INVINC) & 2u)) { id = R(Z_STAGE) == 5u ? 0x75u : 0x1Au; }
        p = RD16((uint16_t)(0x8000u + ((unsigned)id << 1)));
    } else {
        if (R(A_OBJ_FLAG + x) & 0x20u) { return; }
        p = RD16((uint16_t)(0x8770u + (uint8_t)(R(A_OBJ_ID + x) << 1)));
        y = (uint8_t)((R(A_OBJ_FRAMESET + x) >> 4) + 1u);
        id = RD(p + y);
        p = RD16((uint16_t)(((id & 0x80u) ? 0x8750u : 0x8650u) + (uint8_t)(id << 1)));
    }
    c = RD16((uint16_t)(0x82AAu + (uint8_t)(RD(p + 1u) << 1)));
    scr = R(A_OBJ_SCREEN + x);
    oy = R(A_OBJ_Y + x);
    if (R(Z_STAGE) == 3u) {                            /* _oam_priority_set */
        if (scr >= 8u && scr < 0x0Au && oy < 0x69u && oy >= 0x4Cu) { r13 = 0x20u; }
    } else if (R(Z_STAGE) == 7u) {
        if ((scr == 0x1Bu || scr == 0x1Cu || scr == 0x1Fu || scr == 0x20u) && oy >= 0xB9u) { r13 = 0x20u; }
    }
    if (x == 0u && (R(Z_MM_INVINC) & 2u)) { return; }
    spill_parts(m, p, c, 2u, 0u, RD(p), r10, object_sx(m, x),
                (uint8_t)(R(A_OBJ_FLAG + x) & 0x40u), r13);
}

/* _draw_score_bar from a virtual OAM index v (past the 63 when > $F8):
 * the tiles at $F8 and on -- the ones the ROM's @max ($F8 kept, written
 * over) or a full OAM loses -- with the places the unclamped draw gives. */
static void spill_bar_tile(Mm1lMachine *m, unsigned *v, uint8_t *yy, uint8_t tile, uint8_t attr, uint8_t x)
{
    if (*v >= 0xF8u) { spill(m, *yy, tile, attr, x); }
    *v += 4u;
    if (*yy != 0xF8u) { *yy = (uint8_t)(*yy - 8u); }
}

static void spill_vbar(Mm1lMachine *m, unsigned *v, uint8_t a, uint8_t full, uint8_t empty,
                       uint8_t attr, uint8_t x, uint8_t yy)
{
    uint8_t r10 = (uint8_t)(a >> 2), r11 = (uint8_t)(empty - (a & 3u)), k, t;
    for (k = 0u; k != 7u; ++k) {
        if (k < r10) {
            t = full;
            if (t == 0u) { t = r11; if (t == 0u) { t = empty; } }
        } else if (k != r10) {
            t = empty;
        } else {
            t = r11;
            if (t == 0u) { t = empty; }
        }
        spill_bar_tile(m, v, &yy, t, attr, x);
    }
}

static void spill_score_bar(Mm1lMachine *m, unsigned v)
{
    int x;
    uint8_t xx = 0x68u, yy;
    if (!mm3_video_nolimit || (R(Z_STAGE_CLEAR) & 0x80u)) { return; }
    for (x = 6; x >= 0; --x) {
        yy = 0x10u;
        spill_bar_tile(m, &v, &yy, (uint8_t)(R(Z_SCORE + (unsigned)x) | 0xF0u), 1u, xx);
        xx = (uint8_t)(xx + 8u);
    }
    if (R(Z_STAGE_CLEAR) == 0u) {
        uint8_t w = R(Z_WEAPON);
        spill_vbar(m, &v, R(Z_HP), 0xFAu, 0xFEu, 1u, 0x18u, 0x48u);
        spill_vbar(m, &v, R(0x6Au + w), 0xDBu, 0xDFu, 0u, 0x10u, w != 0u ? 0x48u : 0xF8u);
        if (R(Z_BOSS_AI) != 0u) { spill_vbar(m, &v, R(A_BOSS_HP), 0xDBu, 0xDFu, 2u, 0x28u, 0x48u); }
    }
}

/* 7:D16E _draw_object: slot $0C's frame (an object's set by its pointer
 * and timer, bank 6's $8186 and $8000; an enemy's by its id, $8770 and
 * $8650/$8750) at its place less the camera's, from OAM index $0D.
 * Returns 1 when OAM is full (the ROM pulls _sprites' return: done). */
static int draw_object(Mm1lMachine *m)
{
    uint8_t x = R(0x0C), y, a, id;
    uint16_t p;
    long sx;
    a = R(A_OBJ_Y + x);
    if (a == 0xF8u) { return 0; }
    R(0x10) = a;
    if (R(A_OBJ_POINTER + x) != 0xFFu) {
        uint8_t sum = (uint8_t)((R(A_OBJ_TIMER + x) >> 4) + R(A_OBJ_POINTER + x));
        p = RD16((uint16_t)(0x8186u + ((unsigned)sum << 1)));
        R(0x04) = 0x86u;
        R(0x05) = (uint8_t)(0x81u + (sum >> 7));
        R(0x00) = (uint8_t)(p & 0xFFu);
        R(0x01) = (uint8_t)(p >> 8);
        y = (uint8_t)((R(A_OBJ_FRAMESET + x) >> 4) + 1u);
        id = RD(p + y);
        if (x == 1u) {                                 /* the boss: blinking while hit */
            a = R(Z_BOSS_INVINC);
            if (a != 0u) {
                --R(Z_BOSS_INVINC);
                if (a & 2u) { id = R(Z_STAGE) == 5u ? 0x75u : 0x1Au; }
            }
        }
        if (R(A_OBJ_FROZEN + x) == 0u) {
            a = R(A_OBJ_TIMER + x);
            if (a != 0u) {
                if ((a & 0x0Fu) == 1u) {
                    R(A_OBJ_TIMER + x) = 0u;
                } else if (--R(A_OBJ_TIMER + x) == 0u) {
                    R(A_OBJ_TIMER + x) = 0u;
                }
            }
            object_frameset_timer(m, x);
        }
        R(0x05) = (uint8_t)(0x80u | (id >> 7));
        R(0x04) = 0x00u;
        p = RD16((uint16_t)(0x8000u + ((unsigned)id << 1)));
    } else {
        /* 7:D2AB @is_enemies */
        if (R(A_OBJ_FLAG + x) & 0x20u) { return 0; }
        p = RD16((uint16_t)(0x8770u + (uint8_t)(R(A_OBJ_ID + x) << 1)));
        R(0x00) = (uint8_t)(p & 0xFFu);
        R(0x01) = (uint8_t)(p >> 8);
        y = (uint8_t)((R(A_OBJ_FRAMESET + x) >> 4) + 1u);
        id = RD(p + y);
        if (R(A_OBJ_FROZEN + x) == 0u) { object_frameset_timer(m, x); }
        p = RD16((uint16_t)(((id & 0x80u) ? 0x8750u : 0x8650u) + (uint8_t)(id << 1)));
    }
    R(0x00) = (uint8_t)(p & 0xFFu);
    R(0x01) = (uint8_t)(p >> 8);
    /* 7:D208 @oam_sprites_common: count, the coordinates' list, the tiles */
    R(0x12) = 0u;
    R(0x0E) = RD(p);
    {
        uint16_t c = RD16((uint16_t)(0x82AAu + (uint8_t)(RD(p + 1u) << 1)));
        R(0x02) = (uint8_t)(c & 0xFFu);
        R(0x03) = (uint8_t)(c >> 8);
    }
    y = 2u;
    R(0x0F) = (uint8_t)(R(A_OBJ_X + x) - R(Z_SCREEN_X));
    sx = object_sx(m, x);                              /* (R(0x0F), or with wide spawn 16-bit) */
    R(0x11) = (uint8_t)(R(A_OBJ_FLAG + x) & 0x40u);
    oam_priority_set(m, x);
    x = R(0x0D);
    if (R(0x0C) == 0u && (R(Z_MM_INVINC) & 2u)) {     /* Mega Man blinking after a hit */
        R(0x0D) = x;
        return 0;
    }
    for (;;) {
        uint8_t c, yy;
        unsigned s;
        R(OAM_TILE + x) = RD(p + y);
        ++y;
        R(OAM_ATTR + x) = (uint8_t)((RD(p + y) ^ R(0x11)) | R(0x13));
        ++y;
        R(0x0D) = y;
        yy = RD((uint16_t)((R(0x02) | R(0x03) << 8) + R(0x12)));
        a = RD(0x833Au + yy);
        s = (unsigned)a + R(0x10);
        c = (uint8_t)(s >> 8);
        if ((a & 0x80u) ? !c : c) {
            R(OAM_Y + x) = 0xF8u;                      /* @object_hidden */
            y = R(0x0D);
        } else {
            long px;
            R(OAM_Y + x) = (uint8_t)s;
            a = R(0x11) ? RD(0x853Au + yy) : RD(0x843Au + yy);
            px = sx + (int8_t)a;                       /* (the ROM's carry test, a + $0F) */
            if (px < 0L || px > 0xFFL) {
                R(OAM_Y + x) = 0xF8u;
                y = R(0x0D);
            } else {
                R(OAM_X + x) = (uint8_t)px;
                y = R(0x0D);
                x = (uint8_t)(x + 4u);
                if (x == 0xFCu) {                      /* @max */
                    if (mm3_video_nolimit && R(0x0E) > 1u) {   /* (host-only: the object's rest) */
                        spill_parts(m, p, (uint16_t)(R(0x02) | R(0x03) << 8), y, (uint8_t)(R(0x12) + 1u),
                                    (uint8_t)(R(0x0E) - 1u), R(0x10), sx, R(0x11), R(0x13));
                    }
                    return 1;
                }
            }
        }
        ++R(0x12);
        if (--R(0x0E) == 0u) { break; }
    }
    R(0x0D) = x;
    return 0;
}

/* 7:D41A _draw_score_bar_tile: one sprite at Y ($0C x, $0F tile, $12
 * attributes, $0E y -- then 8 higher). */
static uint8_t score_bar_tile(Mm1lMachine *m, uint8_t y)
{
    uint8_t a;
    R(OAM_X + y) = R(0x0C);
    R(OAM_TILE + y) = R(0x0F);
    R(OAM_ATTR + y) = R(0x12);
    a = R(0x0E);
    R(OAM_Y + y) = a;
    if (y == 0xF8u) { return y; }
    y = (uint8_t)(y + 4u);
    if (a == 0xF8u) { return y; }
    R(0x0E) = (uint8_t)(a - 8u);
    return y;
}

/* 7:D3EC _calc_vertical_bar: A's energy (28 = full) as 7 tiles upward
 * ($04 full, $05 empty, less A & 3 for the partial one). */
static uint8_t calc_vertical_bar(Mm1lMachine *m, uint8_t a, uint8_t y)
{
    uint8_t x;
    R(0x10) = (uint8_t)(a >> 2);
    R(0x11) = (uint8_t)(R(0x05) - (a & 3u));
    for (x = 0u; x != 7u; ++x) {
        if (x < R(0x10)) {
            a = R(0x04);
            if (a == 0u) {                             /* (BNE not taken: into @zero_div4 with Z set) */
                a = R(0x11);
                if (a == 0u) { a = R(0x05); }
            }
        } else if (x != R(0x10)) {
            a = R(0x05);
        } else {
            a = R(0x11);
            if (a == 0u) { a = R(0x05); }
        }
        R(0x0F) = a;
        y = score_bar_tile(m, y);
    }
    return y;
}

/* 7:D36E _draw_score_bar: the score's 7 digits; unless the stage is won,
 * the energy bars (Mega Man's, the weapon's, the boss's). */
static void draw_score_bar(Mm1lMachine *m)
{
    uint8_t y = R(0x0D);
    int x;
    if (!(R(Z_STAGE_CLEAR) & 0x80u)) {
        R(0x0C) = 0x68u;
        R(0x12) = 1u;
        for (x = 6; x >= 0; --x) {
            R(0x0E) = 0x10u;
            R(0x0F) = (uint8_t)(R(Z_SCORE + (unsigned)x) | 0xF0u);
            y = score_bar_tile(m, y);
            R(0x0C) = (uint8_t)(R(0x0C) + 8u);
        }
        if (R(Z_STAGE_CLEAR) == 0u) {
            uint8_t w;
            R(0x05) = 0xFEu;
            R(0x04) = 0xFAu;
            R(0x12) = 1u;
            R(0x0C) = 0x18u;
            R(0x0E) = 0x48u;
            y = calc_vertical_bar(m, R(Z_HP), y);
            R(0x12) = 0u;
            R(0x0C) = 0x10u;
            w = R(Z_WEAPON);
            R(0x0E) = w != 0u ? 0x48u : 0xF8u;
            R(0x05) = 0xDFu;
            R(0x04) = 0xDBu;
            y = calc_vertical_bar(m, R(0x6Au + w), y);
            if (R(Z_BOSS_AI) != 0u) {
                R(0x12) = 2u;
                R(0x0C) = 0x28u;
                R(0x0E) = 0x48u;
                y = calc_vertical_bar(m, R(A_BOSS_HP), y);
            }
        }
    }
    R(0x0D) = y;
}

int mm1l_draw_object(Mm1lMachine *m) { return draw_object(m); }

void mm1l_sprites(Mm1lMachine *m)
{
    mm1l_bankswitch(m, 6u);
    mm3_spill_reset(&m->spill);                        /* (host-only) */
    R(0x0D) = 0u;
    mm1l_init_sprites(m, 0u, 0x40u);
    if (R(Z_NMI_FRAME) & 1u) {
        draw_score_bar(m);
        R(0x0C) = 0u;
        do {
            if (draw_object(m)) {
                if (mm3_video_nolimit) {               /* (host-only: the slots it left) */
                    unsigned k;
                    for (k = (unsigned)R(0x0C) + 1u; k < R(Z_SPRITES_PTR); ++k) { spill_object(m, (uint8_t)k); }
                }
                break;
            }
        } while (++R(0x0C) != R(Z_SPRITES_PTR));
    } else {
        int full = 0;
        uint8_t y0;
        R(0x0C) = (uint8_t)(R(Z_SPRITES_PTR) - 1u);
        do {
            if (draw_object(m)) { full = 1; break; }
        } while ((int8_t)--R(0x0C) >= 0);
        y0 = R(0x0D);
        if (!full) { draw_score_bar(m); }
        if (mm3_video_nolimit) {                       /* (host-only: the slots and the bars it left) */
            int k;
            if (full) { for (k = (int)(int8_t)R(0x0C) - 1; k >= 0; --k) { spill_object(m, (uint8_t)k); } }
            spill_score_bar(m, full ? 0xFCu : y0);
        }
    }
    mm1l_bankswitch_05(m);
}
