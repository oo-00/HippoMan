/* mm4_thread1.c -- Mega Man 4's thread 1, transcribed ($C4D9, bank $20
 * $B800).  See mm4_thread1.h. */
#include "core/mm4_thread1.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* $B829: animation X's step ($06F0,x = $80 | Y): its timer ($06F8,x)
 * against the table's rate, then the next frame's three colours (or, $80+,
 * the backdrop) into palette X ($0601,x.. and the fade's copy $0621,x..). */
static void anim_step(Mm4Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a, n;
    unsigned p, i;
    R(0x62) = RD(0xBD2Cu + y);
    R(0x63) = RD(0xBD6Cu + y);
    p = (unsigned)R(0x62) | ((unsigned)R(0x63) << 8);
    a = R(0x06F8u + x);
    R(0x06F8u + x) = (uint8_t)(a + 1u);
    if (a != RD(p + 1u)) { return; }
    R(0x06F8u + x) = 0u;
    a = R(0x06F4u + x);
    R(0x06F4u + x) = (uint8_t)(a + 1u);
    if (a == RD(p)) { R(0x06F4u + x) = 0u; }
    n = RD(p + (uint8_t)(R(0x06F4u + x) + 2u));
    if (n == 0u) {
        R(0x06F0u + R(0x60)) = 0u;
        return;
    }
    p = 0xB8C7u + 3u * n;                              /* $62/$63 = $B8C7 + 3n */
    R(0x62) = (uint8_t)p;
    R(0x63) = (uint8_t)(p >> 8);
    x = (uint8_t)(R(0x60) << 2);
    for (i = 0u; i < 3u; ++i) {
        uint8_t c = RD(p + i);
        if (c & 0x80u) {                              /* the backdrop, and done */
            R(0x0610) = (uint8_t)(c & 0x3Fu);
            R(0x0630) = (uint8_t)(c & 0x3Fu);
            break;
        }
        if (c < 0x40u) {
            R(0x0601u + x) = c;
            R(0x0621u + x) = c;
        }
        ++x;
    }
    ++R(0x61);
    if (R(0x06F0u + R(0x60)) == 0x87u) {               /* palette 2 copied to 3 */
        int k;
        for (k = 3; k >= 0; --k) {
            R(0x0618u + (unsigned)k) = R(0x0608u + (unsigned)k);
            R(0x0638u + (unsigned)k) = R(0x0608u + (unsigned)k);
        }
    }
}

/* $B800: the four palette animations; the palette upload flag ($18) is
 * set if any stepped. */
static void palette_anims(Mm4Machine *m)
{
    if (R(0x0135) != 0u) { return; }
    R(0x60) = 3u;
    R(0x61) = (uint8_t)(R(0x18) & 1u);
    R(0x18) = 0u;
    do {
        uint8_t x = R(0x60), a = R(0x06F0u + x);
        if (a & 0x80u) { anim_step(m, x, (uint8_t)(a & 0x7Fu)); }
    } while ((int8_t)--R(0x60) >= 0);
    R(0x18) = R(0x61);
}

void mm4_thread1_frame(Mm4Machine *m)
{
    uint8_t c, f6;
    int x;
    /* $C4D9: $E4-$E7 rotated right, bit 1 of $E4 xor bit 1 of $E5 in. */
    R(0x00) = (uint8_t)(R(0xE4) & 2u);
    c = (uint8_t)(((R(0x00) ^ R(0xE5)) & 2u) != 0u);
    for (x = 0; x < 4; ++x) {
        uint8_t v = R(0xE4u + (unsigned)x);
        R(0xE4u + (unsigned)x) = (uint8_t)((v >> 1) | (c << 7));
        c = (uint8_t)(v & 1u);
    }
    f6 = R(0xF6);
    R(0xF6) = 0x20u;
    mm4_bankswitch(m);
    palette_anims(m);
    R(0xF6) = f6;
    mm4_bankswitch(m);
}
