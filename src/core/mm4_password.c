/* mm4_password.c -- Mega Man 4's PASS WORD screen (bank $39 $9672) and the
 * castle screens the stage select leads to ($80FE: Dr. Cossack's $8107,
 * Dr. Wily's $83E8), transcribed.  See mm4_password.h.
 *
 * The password grid is 36 sprites at $0200-$028F (6 rows of 6; tile 0
 * empty, 1 a dot), the cursor sprites $0290-$029F.  Cell n's tile is
 * $0201 + 4n; the ROM's tables below hold those byte offsets.  A password
 * is valid ($972D) with exactly six dots: none on the five cells $99AA,
 * exactly one on the eleven E-tank cells $99AF (its index e), and in each
 * of the five groups of four cells $99BA exactly one (index i = 0-3).
 * Groups 0-3 each give two beaten bits of $A9 ($99CE: i 0 the low bit,
 * 1 the high, 2 both, 3 none); every group's i also gives weapons
 * ($99E2: the $0780 bytes set to $9C, copied to $B0-$BF).  The sum over
 * the groups of (1, 1, 2, 0)[i] must equal e.  $AA (the castles) is 0. */
#include "core/mm4_password.h"

#include "core/mm4_ending.h"
#include "core/mm4_front.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* $F6BE with the caller's X: $00 = X, as the ROM's entry stores it. */
static void sfx_x(Mm4Machine *m, uint8_t id, uint8_t x)
{
    R(0x00) = x;
    mm4_sfx(m, id);
}

/* $92C9: text X ($9529) into the NMI's text buffer $0780, $19 = $FF. */
uint8_t mm4_message(Mm4Machine *m, uint8_t x)
{
    uint8_t y = RD(0x9529u + x), a;
    x = 0u;
    for (;;) {
        a = RD(0x952Eu + y);
        R(0x0780u + x) = a;
        if (a == 0xFFu) { break; }
        ++y;
        if (++x == 0u) { break; }
    }
    R(0x19) = a;
    return x;
}

/* $8F49: the password screen (stage $11, room 1, CHR set $17) drawn, text
 * A, its palette ($9509), faded in.  Leaves X = $F0 (the fade's). */
void mm4_password_screen(Mm4Machine *m, uint8_t a)
{
    int y;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_front_reset_vars(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x17u);
    mm4_render_on(m);
    R(0x2A) = 1u;
    R(0x22) = 0x11u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first (mm4_front.c) */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    (void)mm4_message(m, a);
    for (y = 0x1F; y >= 0; --y) { R(0x0620u + (unsigned)y) = RD(0x9509u + (unsigned)y); }
    mm4_thread_wait(m);
    mm4_fade_in(m);
}

/* $983A: the cursor ($0290-$029F) at row $10, column $11 (6: END, wider),
 * hidden every other 4 frames of $95. */
static void password_cursor(Mm4Machine *m)
{
    uint8_t a;
    if (R(0x95) & 0x04u) {
        R(0x0290) = 0xF8u;
        R(0x0294) = 0xF8u;
        R(0x0298) = 0xF8u;
        R(0x029C) = 0xF8u;
        return;
    }
    a = RD(0x999Au + R(0x10));
    R(0x0290) = a;
    R(0x0294) = a;
    a = (uint8_t)(a + 8u);
    R(0x0298) = a;
    R(0x029C) = a;
    a = RD(0x99A1u + R(0x11));
    R(0x0293) = a;
    R(0x029B) = a;
    a = (uint8_t)(a + 8u);
    R(0x0297) = a;
    R(0x029F) = a;
    if (R(0x11) == 6u) {
        a = (uint8_t)(a + 0x10u);
        R(0x0297) = a;
        R(0x029F) = a;
    }
}

/* $9801: the group of four cells from $99BA + Y: $01 their dots, $02 the
 * index (Y) of the last dotted, $03 counted down to 0.  Returns Y + 4. */
static uint8_t password_group(Mm4Machine *m, uint8_t y)
{
    R(0x01) = 0u;
    R(0x02) = 0u;
    R(0x03) = 4u;
    do {
        uint8_t x = RD(0x99BAu + y);
        if (R(0x0201u + x) != 0u) {
            R(0x02) = y;
            ++R(0x01);
        }
        ++y;
    } while (--R(0x03) != 0u);
    return y;
}

/* $972D: END pressed -- the grid checked; 1 if valid (with $0780-$078F,
 * $04, $05 made), 0 if not. */
static int password_valid(Mm4Machine *m)
{
    uint8_t y, x = 0u;
    for (y = 0x90u; y != 0u; y = (uint8_t)(y - 4u)) {
        if (R(0x01FDu + y) != 0u) {
            if (++x == 7u) { return 0; }
        }
    }
    if (x != 6u) { return 0; }
    for (y = 5u; y-- != 0u; ) {                        /* $99AA: cells that must stay empty */
        if (R(0x0201u + RD(0x99AAu + y)) != 0u) { return 0; }
    }
    R(0x00) = 0u;
    for (y = 0x0Bu; y-- != 0u; ) {                     /* $99AF + $0A .. 0: the E-tank cells */
        if (R(0x0201u + RD(0x99AFu + y)) != 0u) {
            if (R(0x00) != 0u) { return 0; }
            R(0x00) = (uint8_t)(y | 0x80u);
        }
    }
    if (!(R(0x00) & 0x80u)) { return 0; }
    for (x = 0x10u; x-- != 0u; ) { R(0x0780u + x) = 0u; }
    R(0x0780) = 0x9Cu;
    R(0x00) = (uint8_t)(R(0x00) & 0x0Fu);
    y = 0u;
    R(0x04) = 0u;
    R(0x05) = 0u;
    do {
        uint8_t a;
        y = password_group(m, y);
        if (R(0x01) != 1u) { return 0; }
        a = (uint8_t)(R(0x02) & 3u);
        if (a != 3u) {
            if (!(a & 2u)) { a = 1u; }
            R(0x04) = (uint8_t)(R(0x04) + a);          /* CLC ADC */
            R(0x05) = (uint8_t)(R(0x05) | RD(0x99CEu + R(0x02)));
            x = (uint8_t)(R(0x02) * 3u);               /* ASL ADC: carry clear ($02 < $14) */
            R(0x06) = y;
            if ((y = RD(0x99E2u + x)) != 0u) {
                R(0x0780u + y) = 0x9Cu;
                if ((y = RD(0x99E3u + x)) != 0u) {
                    R(0x0780u + y) = 0x9Cu;
                    if ((y = RD(0x99E4u + x)) != 0u) { R(0x0780u + y) = 0x9Cu; }
                }
            }
            y = R(0x06);
        }
    } while (y != 0x14u);
    return R(0x00) == R(0x04);
}

/* $9672 */
int mm4_password(Mm4Machine *m)
{
    uint8_t y, x;
    mm4_password_screen(m, 0u);
    R(0x00) = 0xF0u;                                   /* $F6BC keeps X ($F0, the fade's) */
    mm4_music(m, 0x0Du);
    for (y = 0xA0u; y != 0u; --y) { R(0x01FFu + y) = RD(0x98F9u + y); }
    R(0x10) = 0u;
    R(0x11) = 0u;
    R(0x95) = 0u;
    for (;;) {
        uint8_t p = R(0x14);
        int col_done = 0;
        /* $968D: Left/Right: the column ($11: 0-5, 6 END) */
        if (p & 0x03u) {
            x = (uint8_t)(p & 1u);
            sfx_x(m, 0x2Eu, x);
            R(0x00) = R(0x11);
            R(0x11) = (uint8_t)(R(0x11) + RD(0x99A8u + x));
            if (R(0x11) == 6u || R(0x11) == 0xFFu) {
                R(0x10) = 6u;
                R(0x11) = 6u;
                col_done = 1;
            } else if (R(0x11) == 7u) {
                R(0x10) = 0u;
                R(0x11) = 0u;
                col_done = 1;
            } else if (R(0x11) == 5u && R(0x00) == 6u) {
                R(0x10) = 0u;
                col_done = 1;
            }
        }
        /* $96D1: Up/Down: the row ($10: 0-5), not on END */
        if (!col_done && R(0x10) != 6u && (R(0x14) & 0x0Cu)) {
            x = (uint8_t)((R(0x14) & 0x04u) >> 2);
            sfx_x(m, 0x2Eu, x);
            R(0x10) = (uint8_t)(R(0x10) + RD(0x99A8u + x));
            if (R(0x10) == 6u) { R(0x10) = 0u; }
            else if (R(0x10) == 0xFFu) { R(0x10) = 5u; }
        }
        /* $9701: A: a cell's dot toggled, or END: the check */
        if (R(0x14) & 0x80u) {
            if (R(0x11) == 6u) {
                if (password_valid(m)) {
                    /* $97E1 */
                    mm4_sfx(m, 0x2Fu);
                    mm4_thread_timer(m, 0x3Cu);
                    for (x = 0x10u; x-- != 0u; ) { R(0x00B0u + x) = R(0x0780u + x); }
                    R(0xA9) = R(0x05);
                    R(0xAA) = 0u;
                    return 0;                          /* JMP $809D: the stage select */
                }
                /* $981D: the error text 240 frames; the cursor home */
                mm4_sfx(m, 0x2Du);
                R(0x10) = 0u;
                R(0x11) = 0u;
                (void)mm4_message(m, 3u);
                mm4_thread_timer(m, 0xF0u);
                (void)mm4_message(m, 0u);
            } else {
                R(0x00) = (uint8_t)(R(0x10) << 1);
                y = (uint8_t)(((R(0x00) << 1) + R(0x00) + R(0x11)) << 2);
                R(0x0201u + y) = (uint8_t)(R(0x0201u + y) ^ 1u);
            }
        }
        /* $9722 */
        password_cursor(m);
        ++R(0x95);
        mm4_thread_wait(m);
    }
}

/* ---- the castles (from the select, $22 >= 8) ------------------------------ */

/* $821A: the backdrop ($0610) blinks, six times ten frames. */
static void castle_blink(Mm4Machine *m)
{
    R(0x95) = 6u;
    do {
        R(0x0610) = RD(0x889Fu + (R(0x95) & 1u));
        R(0x18) = 0xFFu;
        mm4_thread_timer(m, 0x0Au);
    } while (--R(0x95) != 0u);
}

/* $8627: from castle stage Y on, while $03's low bit (shifted out) is set,
 * that stage's marks ($8B53/$8B5B) as sprites from OAM $97 on; $02 left
 * at the first stage not beaten.  A mark's entries are four OAM bytes,
 * then a 1 (skipped) or the next entry's first byte; 0 ends it. */
static void castle_marks(Mm4Machine *m, uint8_t y)
{
    for (;;) {
        unsigned p;
        uint8_t k = 0u, x, c;
        R(0x02) = y;
        c = (uint8_t)(R(0x03) & 1u);
        R(0x03) = (uint8_t)(R(0x03) >> 1);
        if (!c) { return; }
        R(0x00) = RD(0x8B53u + y);
        R(0x01) = RD(0x8B5Bu + y);
        p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
        x = R(0x97);
        for (;;) {
            uint8_t a = RD(p + k);
            if (a == 0u) { break; }
            R(0x0200u + x) = a;
            ++k;
            R(0x0201u + x) = RD(p + k);
            ++k;
            R(0x0202u + x) = RD(p + k);
            ++k;
            R(0x0203u + x) = RD(p + k);
            ++k;
            if (RD(p + k) == 1u) { ++k; }
            x = (uint8_t)(x + 4u);
            if (x == 0u) { break; }
        }
        R(0x97) = x;
        y = ++R(0x02);
        if (y == 0u) { return; }
    }
}

/* $86B7: X frames of the castle map's blinking marker for the stage
 * $AA's run of low set bits leads to (count in $10; $95 counts). */
static void castle_wait(Mm4Machine *m, uint8_t n)
{
    R(0x10) = n;
    do {
        uint8_t y = 0u, a = R(0xAA), x, c;
        R(0x00) = (uint8_t)((R(0x95) >> 3) & 1u);
        for (;;) {
            c = (uint8_t)(a & 1u);
            a = (uint8_t)(a >> 1);
            if (!c) { break; }
            if (++y == 7u) { break; }
        }
        y = (uint8_t)(y << 2);
        x = RD(0x86FCu + y);
        R(0x01) = RD(0x86FDu + y);
        y = RD(0x86FEu + (uint8_t)(y + R(0x00)));
        do {
            R(0x0201u + x) = RD(0x871Cu + y);
            x = (uint8_t)(x + 4u);
            ++y;
        } while (!(--R(0x01) & 0x80u));
        mm4_thread_wait(m);
        ++R(0x95);
    } while (--R(0x10) != 0u);
}

/* $866B: stage Y's mark drawn from OAM $97 on, an entry at a time: each
 * not followed by a 1 with a click and four frames ($86B7). */
static void castle_next(Mm4Machine *m, uint8_t y)
{
    unsigned p;
    uint8_t k = 0u, x;
    R(0x02) = RD(0x8B53u + y);
    R(0x03) = RD(0x8B5Bu + y);
    p = (unsigned)R(0x02) | ((unsigned)R(0x03) << 8);
    x = R(0x97);
    for (;;) {
        uint8_t a = RD(p + k);
        if (a == 0u) { return; }
        R(0x0200u + x) = a;
        ++k;
        R(0x0201u + x) = RD(p + k);
        ++k;
        R(0x0202u + x) = RD(p + k);
        ++k;
        R(0x0203u + x) = RD(p + k);
        ++k;
        if (RD(p + k) != 1u || ++k == 0u) {           /* INY; BNE: a wrap falls into the click */
            sfx_x(m, 0x1Du, x);
            castle_wait(m, 4u);
        }
        R(0x97) = (uint8_t)(R(0x97) + 4u);
        x = R(0x97);
        if (x == 0u) { return; }
    }
}

/* $8107: Dr. Cossack's castle: its screen (stage $12, room 0, CHR set
 * $3E), the lightning (96 frames), the map, the stages done ($AA's low
 * nibble) and the next. */
static int cossack(Mm4Machine *m)
{
    uint8_t x, y;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x3Eu);
    mm4_render_on(m);
    R(0x22) = 0x12u;
    R(0x2A) = 0u;
    R(0x24) = 0u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first (mm4_front.c) */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    for (y = 0xA0u; y != 0u; --y) { R(0x01FFu + y) = RD(0x88F7u + y); }
    R(0x95) = 0u;
    mm4_music(m, 0xF0u);
    do {                                               /* $814D: the lightning */
        uint8_t a = (uint8_t)(R(0x95) & 0x1Fu);
        y = 0u;
        if (a < 3u) {
            if (a == 0u) { sfx_x(m, 0x1Cu, 0u); }
            y = 0x10u;
        }
        for (x = 0u; x < 4u; ++x, ++y) {
            a = RD(0x87EEu + y);
            R(0x0600u + x) = a;
            R(0x0604u + x) = a;
            a = RD(0x87F2u + y);
            R(0x0608u + x) = a;
            R(0x060Cu + x) = a;
            a = RD(0x87F6u + y);
            R(0x0610u + x) = a;
            R(0x0614u + x) = a;
            a = RD(0x87FAu + y);
            R(0x0618u + x) = a;
            R(0x061Cu + x) = a;
        }
        R(0x18) = 0xFFu;
        mm4_thread_wait(m);
    } while (++R(0x95) != 0x60u);
    for (x = 0x20u; x-- != 0u; ) { R(0x0620u + x) = RD(0x87CEu + x); }
    for (y = 0x30u; y != 0u; y = (uint8_t)(y + 4u)) { R(0x0200u + y) = 0xF8u; }
    mm4_fade_in(m);
    R(0x00) = 0xF0u;                                   /* X after the fade */
    mm4_music(m, 0x3Cu);
    mm4_thread_timer(m, 0u);
    mm4_thread_timer(m, 0u);
    castle_blink(m);
    for (x = 0x10u; x-- != 0u; ) {
        uint8_t a = RD(0x87AEu + x);
        R(0x0600u + x) = a;
        R(0x0620u + x) = a;
        if (x < 8u) {
            R(0x0610u + x) = a;
            R(0x0630u + x) = a;
        }
    }
    R(0x18) = 0xFFu;                                   /* STY: Y = $FF */
    for (y = 0x20u; y != 0u; --y) { R(0x022Fu + y) = RD(0x8997u + y); }
    R(0x97) = 0x50u;
    R(0x03) = (uint8_t)(R(0xAA) & 0x0Fu);
    castle_marks(m, 0u);
    castle_wait(m, 0xB4u);
    y = R(0x02);
    R(0x22) = (uint8_t)(y + 8u);
    castle_next(m, y);
    castle_wait(m, 0xF0u);
    R(0x2A) = 0u;
    R(0x24) = 0u;
    return R(0x22);
}

/* $83E8: Dr. Wily's castle ($AA >= $0F): its screen (stage $12, room 2,
 * CHR set $3F), the map, the stages done ($AA's high nibble) and the
 * next. */
int mm4_castle_wily(Mm4Machine *m)
{
    uint8_t x, y;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_front_reset_vars(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x3Fu);
    mm4_render_on(m);
    R(0x22) = 0x12u;
    R(0x2A) = 2u;
    R(0x24) = 0u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first (mm4_front.c) */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    for (x = 0x20u; x-- != 0u; ) { R(0x0620u + x) = RD(0x880Eu + x); }
    mm4_music(m, 0x3Bu);
    mm4_thread_wait(m);
    mm4_fade_in(m);
    mm4_thread_timer(m, 0xF0u);                        /* LDA #0 / JSR $FF15: X is the fade's $F0 */
    mm4_thread_timer(m, 0u);                           /* ... then 0: 256 */
    castle_blink(m);
    for (x = 0x20u; x-- != 0u; ) {
        uint8_t a = RD(0x882Eu + x);
        R(0x0600u + x) = a;
        R(0x0620u + x) = a;
    }
    R(0x18) = 0xFFu;
    y = R(0xAA) == 0x7Fu ? 0x2Cu : 0x1Cu;
    for (; y != 0u; --y) { R(0x0227u + y) = RD(0x89DFu + y); }
    R(0x97) = 0x54u;
    R(0x03) = (uint8_t)(R(0xAA) >> 4);
    castle_marks(m, 4u);
    castle_wait(m, 0xB4u);
    y = R(0x02);
    R(0x22) = (uint8_t)(y + 8u);
    castle_next(m, y);
    castle_wait(m, 0xB4u);
    R(0x2A) = 0u;
    R(0x24) = 0u;
    return R(0x22);
}

/* $833C: Dr. Cossack's castle screen after one of its stages won: as
 * $8107 without the lightning (CHR set $3E, stage $12 room 0), the map,
 * the stages done ($AA's low nibble) and the next. */
static int cossack_next(Mm4Machine *m)
{
    uint8_t y;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_front_reset_vars(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x3Eu);
    mm4_render_on(m);
    R(0x22) = 0x12u;
    R(0x2A) = 0u;
    R(0x24) = 0u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first (mm4_front.c) */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    for (y = 0x30u; y != 0u; --y) { R(0x01FFu + y) = RD(0x88F7u + y); }
    for (y = 0x20u; y-- != 0u; ) { R(0x0620u + y) = RD(0x87CEu + y); }
    mm4_music(m, 0x3Cu);
    mm4_thread_wait(m);
    mm4_fade_in(m);
    mm4_thread_timer(m, 0u);
    mm4_thread_timer(m, 0u);
    castle_blink(m);
    for (y = 0x20u; y-- != 0u; ) {
        uint8_t a = RD(0x87AEu + y);
        R(0x0600u + y) = a;
        R(0x0620u + y) = a;
    }
    R(0x18) = 0xFFu;                                   /* STY: Y = $FF */
    for (y = 0x20u; y != 0u; --y) { R(0x022Fu + y) = RD(0x8997u + y); }
    R(0x97) = 0x50u;
    R(0x03) = (uint8_t)(R(0xAA) & 0x0Fu);
    castle_marks(m, 0u);
    castle_wait(m, 0xB4u);
    y = R(0x02);
    R(0x22) = (uint8_t)(y + 8u);
    castle_next(m, y);
    castle_wait(m, 0xB4u);
    R(0x2A) = 0u;
    R(0x24) = 0u;
    return R(0x22);
}

/* $398CAB: a castle stage won, $AA's bit set. */
int mm4_castle_won(Mm4Machine *m)
{
    if (R(0xAA) == 0x0Fu) { return mm4_cossack_scene(m); }   /* $90C7 */
    return R(0xAA) < 0x0Fu ? cossack_next(m) : mm4_castle_wily(m);
}

/* $80FE */
int mm4_castle(Mm4Machine *m)
{
    if (m->castle > 0 && m->castle <= 9) {             /* the knob (tools/mm4_knobs.lua) */
        int n = m->castle;
        m->castle = 0;
        if (n == 9) {                                  /* the ending: $30 = $13, on at $C7F6 */
            R(0x30) = 0x13u;
            m->ending = 1;
            return R(0x22);
        }
        R(0xAA) = (uint8_t)(n <= 4 ? (1u << (n - 1)) - 1u : 0x0Fu | (((1u << (n - 5)) - 1u) << 4));   /* stage n's marks */
    }
    return R(0xAA) < 0x0Fu ? cossack(m) : mm4_castle_wily(m);
}
