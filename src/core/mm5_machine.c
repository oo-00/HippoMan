/* mm5_machine.c -- the machine the lifted Mega Man 5 runs on.  See
 * mm5_machine.h; the routines are MM5's fixed bank ($1E/$1F), transcribed
 * from the refreshing-lemonade disassembly (third_party/mm5_rl), cited by
 * address. */
#include "core/mm5_machine.h"

#include <string.h>

#define LINE_NMI      (-21)           /* the NMI: taken on line 241 */
#define LINE_THREAD   (-2)            /* the game thread's writes: see mm3_machine.h */

#define IRQ_LO   0xC280u              /* the split handlers by $9A, lo and hi */
#define IRQ_HI   0xC288u
#define IRQ_NODELAY 0xC290u           /* nonzero: no delay loop before the handler */

/* ---- the bus ---------------------------------------------------------------- */

static int g_timed;                   /* in the NMI or an IRQ handler: see cycles() */

static void log_write(Mm5Machine *m, uint16_t addr, uint8_t v)
{
    if (m->nwrites < MM5_MAX_VIDEO_WRITES) {
        Mm3VideoWrite *w = &m->writes[m->nwrites++];
        w->line = m->line;
        w->dot = m->dot;
        w->addr = addr;
        w->val = v;
        w->thread = (uint8_t)!g_timed;
    } else if (!m->mega && !m->log_drop) {            /* (the Mega Game, the platform: no ROM lags; a long draw's log full, dropped) */
        mm5_fault(m, 0u);
    }
}

void mm5_fault(Mm5Machine *m, uint32_t where)
{
    if (m->faults < 8u) { m->fault_pc[m->faults] = where; }
    ++m->faults;
}

static unsigned ciram_index(const Mm3Mmc3 *mp, unsigned a)
{
    unsigned table = (a >> 10) & 3u;
    unsigned phys = mp->mirroring ? (table >> 1) : (table & 1u);
    return phys * 0x400u + (a & 0x3FFu);
}

static void vram_write(Mm5Machine *m, uint8_t v)
{
    unsigned a = m->regs.v & 0x3FFFu;
    if (a >= 0x3F00u) {
        unsigned i = a & 0x1Fu;
        if ((i & 0x13u) == 0x10u) { i &= 0x0Fu; }
        m->palette[i] = (uint8_t)(v & 0x3Fu);          /* six bits kept (a $80 in the buffer: refight $01's flash) */
    } else if (a >= 0x2000u) {
        m->ciram[ciram_index(&m->regs.mapper, a)] = v;
    }                                                  /* CHR-ROM: a write there is lost */
    m->regs.v = (uint16_t)((m->regs.v + ((m->regs.ctrl & 0x04u) ? 32u : 1u)) & 0x7FFFu);
}

uint8_t mm5_rd(Mm5Machine *m, uint16_t addr)
{
    if (addr < 0x2000u) { return m->ram[addr & 0x7FFu]; }
    if (addr >= 0x8000u) { return mm3_mmc3_read(&m->regs.mapper, &m->rom, addr); }
    if ((addr & 0xE007u) == 0x2002u) {
        m->regs.w = 0u;
        return 0x80u;
    }
    return 0u;
}

void mm5_wr(Mm5Machine *m, uint16_t addr, uint8_t v)
{
    if (addr < 0x2000u) {
        m->ram[addr & 0x7FFu] = v;
    } else if (addr < 0x4000u) {
        uint16_t r = (uint16_t)(0x2000u | (addr & 7u));
        if (r == 0x2007u) {
            if (!g_timed) { mm5_lag_count(m); }
            vram_write(m, v);
            ++m->n2007;
        } else if (r == 0x2000u || r == 0x2001u || r == 0x2005u || r == 0x2006u) {
            if (r == 0x2001u) {
                if (!g_timed) { mm5_lag_count(m); }
                m->n2007 = 0u;
            }
            log_write(m, r, v);
            mm3_video_write(&m->regs, r, v);
        }
    } else if (addr == 0x4014u) {
        unsigned i;
        for (i = 0u; i < 256u; ++i) { m->oam[i] = m->ram[((unsigned)v << 8 | i) & 0x7FFu]; }
        mm3_spill_latch(&m->spill, &m->ram[((unsigned)v << 8) & 0x700u]);   /* (host-only: "no flicker") */
    } else if (addr >= 0x8000u) {
        log_write(m, addr, v);
        mm3_video_write(&m->regs, addr, v);
    }
}

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define WR(a, v)  mm5_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]

static void cycles(Mm5Machine *m, unsigned c)
{
    unsigned d;
    if (!g_timed) { return; }
    d = m->dot + 3u * c;
    while (d >= 341u) { d -= 341u; ++m->line; }
    m->dot = (uint16_t)d;
}

#define TW(c, a, v) do { cycles(m, (c)); WR((a), (v)); } while (0)

/* ---- sound ------------------------------------------------------------------- */

/* $FEC5D: the id into the ring at $DC if its slot is free; $00 = the caller's
 * X, $01 = the id.  $FEC5B also stores it in $D9. */
void mm5_sfx(Mm5Machine *m, uint8_t id, uint8_t x)
{
    m->carry = R(0xDCu + (R(0xDA) & 7u)) >= 0x88u;    /* its CMP #$88 */
    R(0x00) = x;
    R(0x01) = id;
    mm3_audio_sfx_queue(&m->audio, id);
}

void mm5_music(Mm5Machine *m, uint8_t id, uint8_t x)
{
    m->carry = R(0xDCu + (R(0xDA) & 7u)) >= 0x88u;
    R(0x00) = x;
    R(0x01) = id;
    mm3_audio_music_queue(&m->audio, id);
}

/* ---- bank switching ---------------------------------------------------------- */

/* $FF43: R6 = $F5, R7 = $F6, the select byte kept in $F2 ($F3/$F4 the
 * banks); $F7 counts in, so an NMI meanwhile leaves the sound for after
 * ($F8, $FF68).  The port's NMI comes only at a wait or a counted write:
 * never inside. */
void mm5_bankswitch(Mm5Machine *m)
{
    ++R(0xF7);
    R(0xF2) = 6u;
    WR(0x8000, 6u);
    R(0xF3) = R(0xF5);
    WR(0x8001, R(0xF5));
    R(0xF2) = 7u;
    WR(0x8000, 7u);
    R(0xF4) = R(0xF6);
    WR(0x8001, R(0xF6));
    --R(0xF7);
    if (R(0xF8) != 0u) { mm5_fault(m, 0x1FFF68u); }
}

void mm5_banks_a(Mm5Machine *m, uint8_t a)
{
    R(0xF5) = a;
    R(0xF6) = (uint8_t)(a + 1u);
    mm5_bankswitch(m);
}

void mm5_mirroring(Mm5Machine *m, uint8_t a)
{
    WR(0xA000, a);
    R(0x2C) = a;
}

/* ---- PPU helpers ------------------------------------------------------------- */

void mm5_render_off(Mm5Machine *m)
{
    ++R(0xF0);
    R(0xFE) = 0u;
    WR(0x2001, 0u);
}

void mm5_render_on(Mm5Machine *m)
{
    /* A lag NMI after the last counted write lands (all but always) in the
     * work before this -- rendering still off ($F0): taken here, not at the
     * $2001 write (the ending's star screen, $0EA0BD). */
    if (!g_timed) { mm5_lag_count(m); }
    --R(0xF0);
    R(0xFE) = 0x18u;
    WR(0x2001, 0x18u);
}

/* $C343: A = the page to fill ($20+ a nametable: 4 pages of X, then its
 * attributes with Y; below $20 CHR, Y pages -- CHR-ROM here: faulted). */
void mm5_fill_nt(Mm5Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    unsigned n, i;
    R(0x00) = a;
    R(0x01) = x;
    R(0x02) = y;
    (void)RD(0x2002);
    WR(0x2000, R(0xFF) & 0xFEu);
    WR(0x2006, a);
    WR(0x2006, 0u);
    if (a < 0x20u) { mm5_fault(m, 0x1EC363u); return; }
    n = 4u;
    for (i = 0u; i < n * 256u; ++i) { WR(0x2007, x); }
    WR(0x2006, (uint8_t)(a + 3u));                      /* ADC #$02 with the CMP's carry set */
    WR(0x2006, 0xC0u);
    for (i = 0u; i < 0x40u; ++i) { WR(0x2007, y); }
}

/* $C391: the sprites from X on hidden. */
void mm5_clear_oam(Mm5Machine *m, uint8_t x)
{
    unsigned i;
    for (i = x; i < 256u; i += 4u) { R(0x0200u + i) = 0xF8u; }
}

/* $C39D: object slots 1-23 emptied; $74 = 0. */
void mm5_clear_slots(Mm5Machine *m)
{
    unsigned x;
    for (x = 0x17u; x != 0u; --x) {
        R(0x0300u + x) = 0u;
        R(0x05A0u + x) = 0u;
        R(0x05B8u + x) = 0u;
        R(0x0450u + x) = 0u;
        R(0x0438u + x) = 0xFFu;
    }
    R(0x74) = 0u;
}

/* $C3B8: the splits, the scrolls and the queue at $0680 cleared. */
void mm5_reset_vars(Mm5Machine *m)
{
    int y;
    R(0x99) = 0u;
    R(0x46) = 0u;
    R(0x78) = 0u;
    R(0x79) = 0u;
    R(0x7A) = 0u;
    R(0x7B) = 0u;
    R(0xFA) = 0u;
    R(0xFB) = 0u;
    R(0xFC) = 0u;
    R(0xFD) = 0u;
    R(0x9B) = 0x88u;
    for (y = 0x3F; y >= 0; --y) { R(0x0680u + (unsigned)y) = 0u; }
    R(0x58) = 0u;
    R(0x57) = 0x50u;
    if (R(0x26) == 0x0Au) { R(0x43) = 0u; }
}

/* $C29C: the queue at $0780 (address hi/lo, count-1, bytes; $80+ ends). */
static void screen_update(Mm5Machine *m, uint8_t x)
{
    for (;;) {
        uint8_t a = R(0x0780u + x), y;
        if (a & 0x80u) { cycles(m, 4u + 3u + 6u); return; }   /* LDA / BMI taken / RTS */
        TW(4u + 2u + 4u, 0x2006, a);
        TW(4u + 4u, 0x2006, R(0x0781u + x));
        y = R(0x0782u + x);
        cycles(m, 4u);
        for (;;) {
            TW(4u + 4u, 0x2007, R(0x0783u + x));
            ++x;
            if ((int8_t)--y < 0) { cycles(m, 2u + 2u + 2u); break; }
            cycles(m, 2u + 2u + 3u);
        }
        x = (uint8_t)(x + 3u);
        if (x == 0u) { cycles(m, 6u + 2u + 6u); return; }
        cycles(m, 6u + 3u);
    }
}

void mm5_screen_update(Mm5Machine *m, uint8_t x)
{
    screen_update(m, x);
}

void mm5_update_now(Mm5Machine *m)
{
    R(0x19) = 0u;
    screen_update(m, 0u);
}

/* $C2E5: the pads (the expansion port's bits read as 0); pad 2 cleared. */
uint8_t mm5_joy(Mm5Machine *m)
{
    uint8_t p1 = 0u, p2 = 0u, y = 0u;
    int i, x;
    for (i = 0; i < 8; ++i) {
        p1 = (uint8_t)((p1 << 1) | ((m->pads >> i) & 1u));
        p2 = (uint8_t)((p2 << 1) | ((m->pads >> (8 + i)) & 1u));
    }
    R(0x00) = 0u;
    R(0x01) = 0u;
    R(0x14) = p1;
    R(0x15) = p2;
    for (x = 1; x >= 0; --x) {
        uint8_t now = R(0x14u + (unsigned)x);
        y = now;
        R(0x14u + (unsigned)x) = (uint8_t)((now ^ R(0x16u + (unsigned)x)) & now);
        R(0x16u + (unsigned)x) = now;
    }
    for (x = 3; x >= 0; --x) {
        uint8_t b = R(0x14u + (unsigned)x);
        if ((b & 0x0Cu) == 0x0Cu || (b & 0x03u) == 0x03u) { R(0x14u + (unsigned)x) = (uint8_t)(b & 0xF0u); }
    }
    R(0x15) = 0u;
    R(0x17) = 0u;
    return y;
}

/* $C3F1 / $C3EB: the palette ($0620) faded out or in, 4 frames a step;
 * $A9's bits (one per palette) keep a palette as it is; $1B held up
 * meanwhile (the palette animations wait). */
static void fade(Mm5Machine *m, uint8_t start, uint8_t step)
{
    R(0x0F) = start;
    R(0x0D) = step;
    ++R(0x1B);
    R(0x0E) = 4u;
    for (;;) {
        int y;
        uint8_t keep = R(0xA9), n;
        for (y = 0x1F; y >= 0; --y) {
            if ((y & 3) == 3) {
                int c = R(0xA9) & 1u;
                R(0xA9) = (uint8_t)(R(0xA9) >> 1);
                if (c) { y -= 3; continue; }
            }
            {
                uint8_t v = (uint8_t)(R(0x0620u + (unsigned)y) - R(0x0F));
                R(0x0600u + (unsigned)y) = (v & 0x80u) ? 0x0Fu : v;
            }
        }
        R(0x0610) = R(0x0600);
        R(0x18) = 0xFFu;
        R(0xA9) = keep;
        for (n = R(0x0E); n != 0u; --n) { mm5_wait(m, 1u); }
        R(0x0F) = (uint8_t)(R(0x0F) + R(0x0D));
        if (R(0x0F) == 0x50u || (R(0x0F) & 0x80u)) { break; }
    }
    R(0xA9) = 0u;
    --R(0x1B);
}

void mm5_fade_out(Mm5Machine *m) { fade(m, 0x10u, 0x10u); }
void mm5_fade_in(Mm5Machine *m)  { fade(m, 0x30u, 0xF0u); }

/* $C12B-$C168: the sound, as the NMI (or $C1E7's IRQ) returns through
 * $C147 into $FF68. */
static void nmi_audio(Mm5Machine *m)
{
    /* $C12B: the RTI goes to $C147, which calls $FF68 on the way back: the
     * sound banks in, the ring drained ($FF84), a frame of the driver, then
     * $FF43 puts $F5/$F6 back.  $A7/$A8 keep the interrupted X/Y (X: the
     * stack pointer $C147 took; the scheduler's $F9). */
    if (R(0xF7) != 0u) { ++R(0xF8); return; }
    R(0xF2) = 6u;
    WR(0x8000, 6u);
    WR(0x8001, 0x18u);
    R(0xF2) = 7u;
    WR(0x8000, 7u);
    WR(0x8001, 0x19u);
    m->audio.apu_n = 0u;
    {
        uint8_t y = 1u;
        unsigned i;
        for (i = m->lag_i; i < m->nlags && m->lags[i].frame + 1u <= m->frame; ++i) {
            if (m->lags[i].place == MM5_LAG_AUDIO_Y && m->lags[i].frame + 1u == m->frame) { y = (uint8_t)m->lags[i].arg; }
        }
        R(0xA7) = 0xF9u;
        R(0xA8) = y;
        mm3_audio_nmi(&m->audio, y);
    }
    R(0xF8) = 0u;
    mm5_bankswitch(m);
}

/* ---- the NMI ($C000) --------------------------------------------------------- */

static void nmi(Mm5Machine *m)
{
    int x;
    m->line = LINE_NMI;
    m->dot = 1u;
    g_timed = 1;
    ++m->frame;
    cycles(m, 15u + 16u + 3u);                        /* the interrupt, PHP..PHA, LDA $F0 */
    if (R(0xF0) != 0u) {                              /* rendering off: only the threads' clock */
        cycles(m, 2u + 3u);
        goto clock;
    }
    cycles(m, 3u + 3u);                               /* BEQ taken, LDA $95 */
    if (R(0x95) != 0u) {                              /* a picture being drawn: no uploads */
        cycles(m, 2u + 3u);
    } else {
        cycles(m, 3u + 43u);
        R(0x60) = (uint8_t)(R(0x19) | R(0x1A));
        R(0xA2) = R(0xFA);
        R(0xA4) = R(0xFC);
        R(0xA5) = (uint8_t)(R(0xFD) & 3u);
        R(0x9C) = R(0x9B);
        R(0x9A) = R(0x99);
        if (R(0x99) == 5u) {
            cycles(m, 2u + 6u);
            R(0xA4) = R(0x78);
        } else {
            cycles(m, 3u);
        }
        TW(3u + 2u + 4u, 0x2000, R(0xFF) & 0x78u);
        TW(2u + 4u, 0x2001, 0u);
        cycles(m, 4u + 2u + 4u + 513u);               /* $2003, the OAM DMA */
        WR(0x4014, 0x02u);
        cycles(m, 3u);
        if (R(0x1C) != 0u) {
            cycles(m, 2u + 2u + 3u + 2u + 6u);
            R(0x1C) = 0u;
            screen_update(m, 0x50u);
        } else {
            cycles(m, 3u);
        }
        cycles(m, 3u);
        if (R(0x19) != 0u) { cycles(m, 2u + 6u + 2u + 3u); mm5_update_now(m); }
        else               { cycles(m, 3u); }
        cycles(m, 3u);
        if (R(0x1A) != 0u) {
            TW(2u + 3u + 2u + 2u + 4u, 0x2000, (R(0xFF) & 0x7Fu) | 0x04u);
            cycles(m, 2u + 3u + 6u);
            R(0x1A) = 0u;
            screen_update(m, 0u);
            TW(3u + 2u + 4u, 0x2000, R(0xFF) & 0x7Fu);
        } else {
            cycles(m, 3u);
        }
        cycles(m, 3u);
        if (R(0x18) == 0u) {
            cycles(m, 3u);
        } else if (cycles(m, 2u + 3u), R(0x60) != 0u) {
            cycles(m, 3u);
        } else {
            unsigned i;
            cycles(m, 2u + 2u + 3u + 4u);
            R(0x18) = 0u;
            (void)RD(0x2002);
            TW(2u + 4u, 0x2006, 0x3Fu);
            TW(4u, 0x2006, 0x00u);
            cycles(m, 2u);
            for (i = 0u; i < 0x20u; ++i) {
                TW(4u + 4u, 0x2007, R(0x0600u + i));
                cycles(m, i < 0x1Fu ? 2u + 2u + 3u : 2u + 2u + 2u);
            }
            TW(2u + 4u, 0x2006, 0x3Fu);
            TW(4u, 0x2006, 0x00u);
            TW(4u, 0x2006, 0x00u);
            TW(4u, 0x2006, 0x00u);
        }
        /* $C0AC: the six CHR banks from $EA-$EF, the select byte back. */
        cycles(m, 2u);
        for (x = 5; x >= 0; --x) {
            TW(4u, 0x8000, (uint8_t)x);
            TW(4u + 4u, 0x8001, R(0xEAu + (unsigned)x));
            cycles(m, x != 0 ? 2u + 3u : 2u + 2u);
        }
        TW(3u + 4u, 0x8000, R(0xF2));
    }
    /* $C0BE: the scroll, the mask, the control, the split. */
    cycles(m, 3u + 2u);
    if (R(0x9A) == 4u) {
        cycles(m, 2u + 4u);
        (void)RD(0x2002);
        TW(3u + 4u, 0x2005, R(0x78));
        TW(2u + 4u, 0x2005, 0u);
        cycles(m, 3u);
    } else {
        cycles(m, 3u + 4u);
        (void)RD(0x2002);
        TW(3u + 4u, 0x2005, R(0xA4));
        TW(3u + 4u, 0x2005, R(0xA2));
    }
    TW(3u + 4u, 0x2001, R(0xFE));
    TW(3u + 3u + 4u, 0x2000, R(0xA5) | R(0xFF));
    TW(3u + 4u, 0xC000, R(0x9C));
    TW(4u, 0xC001, R(0x9C));
    TW(3u + 5u, 0xE000u + R(0x96), R(0x9C));
    if (R(0x96) != 0u) {
        R(0x97) = RD(IRQ_LO + R(0x9A));
        R(0x98) = RD(IRQ_HI + R(0x9A));
    }
clock:
    /* $C107: the frame count, the slots' timers. */
    g_timed = 0;
    ++R(0x92);
    R(0x90) = 0xFFu;
    for (x = 0; x < 16; x += 4) {
        if (R(0x80u + (unsigned)x) == 1u && --R(0x81u + (unsigned)x) == 0u) { R(0x80u + (unsigned)x) = 4u; }
    }
    if (R(0x9A) == 4u) { return; }                     /* the audio from the IRQ ($C1E7) */
    nmi_audio(m);
}

/* ---- the IRQ ($C169) --------------------------------------------------------- */

#define IW(n, a, v) do { cycles(m, (n)); WR((a), (v)); } while (0)

static void irq_next(Mm5Machine *m, uint16_t h)
{
    R(0x97) = (uint8_t)(h & 0xFFu);
    R(0x98) = (uint8_t)(h >> 8);
}

/* The $78 (bit 0) / $79 (bit 1) a split reads: the last frame's when
 * the ROM's IRQ came before the game thread set it (MM5_LAG_SPLIT). */
static uint8_t split_val(const Mm5Machine *m, uint8_t a)
{
    unsigned i;
    for (i = 0u; i < m->nlags; ++i) {
        if (m->lags[i].place == MM5_LAG_SPLIT && m->lags[i].frame == m->frame &&
            (m->lags[i].arg & (a == 0x78u ? 1u : 2u))) {
            return a == 0x78u ? m->irq_prev78 : m->irq_prev[0];
        }
    }
    return m->ram[a];
}

static void irq(Mm5Machine *m, int line)
{
    uint16_t h;
    m->line = (int16_t)line;
    m->dot = 260u;
    g_timed = 1;
    cycles(m, 5u + 7u + 16u);
    IW(4u, 0xE000, 0u);
    IW(4u, 0xE001, 0u);
    cycles(m, 3u + 4u);                               /* LDX $9A, LDA $C290,x */
    if (RD(IRQ_NODELAY + R(0x9A)) != 0u) { cycles(m, 3u); }
    else                                 { cycles(m, 2u + 2u + 7u * 7u - 1u); }
    cycles(m, 5u);                                    /* JMP ($0097) */
    h = (uint16_t)(R(0x97) | (R(0x98) << 8));
    switch (h) {
    case 0xC276:
        cycles(m, 0u);
        break;
    case 0xC185:                                      /* the row at $79:$78 + the scroll's column */
        cycles(m, 4u);
        (void)RD(0x2002);
        IW(3u + 2u + 2u + 2u + 3u + 3u + 4u, 0x2006, R(0x79));
        IW(4u, 0x2006, (uint8_t)((R(0xA4) >> 3) | R(0x78)));
        IW(3u + 4u, 0x2000, R(0xFF));
        IW(3u + 4u, 0x2005, R(0xA4));
        IW(2u + 4u, 0x2005, 0u);
        cycles(m, 3u);
        break;
    case 0xC1A9:                                      /* $2300, the other table */
        cycles(m, 4u);
        (void)RD(0x2002);
        IW(2u + 4u, 0x2006, 0x23u);
        IW(2u + 4u, 0x2006, 0x00u);
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        IW(3u + 2u + 3u + 4u, 0x2000, (uint8_t)((R(0xA5) ^ 1u) | R(0xFF)));
        cycles(m, 3u);
        break;
    case 0xC1CA:
        cycles(m, 4u);
        (void)RD(0x2002);
        IW(3u + 4u, 0x2005, split_val(m, 0x78u));
        IW(2u + 4u, 0x2005, 0u);
        IW(2u + 4u, 0xC000, 0x2Eu);
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC204u);
        return;
    case 0xC204:
    case 0xC213:
        cycles(m, 4u);
        (void)RD(0x2002);
        if (h == 0xC204u) {
            IW(3u + 4u, 0x2005, R(0xA4));
            IW(3u + 4u, 0x2005, R(0xA2));
            if (R(0xA2) == 0u) { cycles(m, 3u); break; }
            cycles(m, 2u + 4u);
            (void)RD(0x2002);
        }
        IW(3u + 4u, 0x2006, R(0x7A));
        IW(3u + 4u, 0x2006, R(0x7B));
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        IW(3u + 4u, 0x2000, R(0xFF));
        cycles(m, 3u);
        break;
    case 0xC22F:                                      /* $29C0, the table below */
        cycles(m, 4u);
        (void)RD(0x2002);
        IW(2u + 4u, 0x2006, 0x29u);
        IW(2u + 4u, 0x2006, 0xC0u);
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        IW(3u + 2u + 4u, 0x2000, R(0xFF) | 2u);
        cycles(m, 3u);
        break;
    case 0xC24D:
        cycles(m, 4u);
        (void)RD(0x2002);
        IW(3u + 4u, 0x2005, split_val(m, 0x78u));
        IW(2u + 4u, 0x2005, 0u);
        IW(2u + 4u, 0xC000, 0x1Fu);
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC269u);
        return;
    case 0xC269:
        cycles(m, 4u);
        (void)RD(0x2002);
        IW(3u + 4u, 0x2005, split_val(m, 0x79u));
        IW(2u + 4u, 0x2005, 0u);
        break;
    case 0xC1E7:                                      /* the far background's scroll; the sound */
    {
        uint8_t v79 = R(0x79), va2 = R(0xA2), v7a = R(0x7A);
        unsigned i;
        for (i = 0u; i < m->nlags; ++i) {             /* (read before the game thread set them) */
            if (m->lags[i].place == MM5_LAG_STALE && m->lags[i].frame == m->frame) {
                v79 = m->irq_prev[0];
                va2 = m->irq_prev[1];
                v7a = m->irq_prev[2];
            }
        }
        cycles(m, 4u);
        (void)RD(0x2002);
        IW(3u + 4u, 0x2005, v79);
        IW(3u + 4u, 0x2005, va2);
        IW(3u + 4u, 0xC000, v7a);
    }
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC204u);
        {                                             /* (the ring as the IRQ found it: the game's later */
            uint8_t hide[8], da = (uint8_t)(R(0xDA) & 7u), k = 0xFFu;   /* sounds not yet queued) */
            unsigned i;
            for (i = 0u; i < m->nlags; ++i) {
                if (m->lags[i].place == MM5_LAG_RING && m->lags[i].frame == m->frame) { k = (uint8_t)(m->lags[i].arg & 7u); }
            }
            if (k != 0xFFu) {
                for (i = k; (i & 7u) != da; ++i) {
                    hide[i & 7u] = R(0xDCu + (i & 7u));
                    R(0xDCu + (i & 7u)) = 0x88u;
                }
            }
            nmi_audio(m);
            if (k != 0xFFu) {
                for (i = k; (i & 7u) != da; ++i) { R(0xDCu + (i & 7u)) = hide[i & 7u]; }
            }
        }
        return;
    default:
        mm5_fault(m, 0x1E0000u | h);
        break;
    }
    IW(4u, 0xE000, 0u);                               /* $C276 */
}

static void finish_frame(Mm5Machine *m)
{
    Mm3Mmc3 c = m->frame_regs.mapper;
    uint8_t mask = m->frame_regs.mask, ctrl = m->frame_regs.ctrl;
    unsigned i = 0u;
    int line;
    for (line = -1; line < 240; ++line) {
        long at = (long)line * 341L + 260L;
        int clk;
        while (i < m->nwrites && (long)m->writes[i].line * 341L + m->writes[i].dot <= at) {
            const Mm3VideoWrite *w = &m->writes[i++];
            if (w->addr == 0x2001u) { mask = w->val; }
            else if (w->addr == 0x2000u) { ctrl = w->val; }
            else if (w->addr >= 0xC000u) { mm3_mmc3_write(&c, w->addr, w->val); }
        }
        clk = (ctrl & 0x18u) == 0x08u;
        if ((ctrl & 0x18u) == 0x10u) {
            at = (long)line * 341L + 324L;
            while (i < m->nwrites && (long)m->writes[i].line * 341L + m->writes[i].dot <= at) {
                const Mm3VideoWrite *w = &m->writes[i++];
                if (w->addr == 0x2001u) { mask = w->val; }
                else if (w->addr == 0x2000u) { ctrl = w->val; }
                else if (w->addr >= 0xC000u) { mm3_mmc3_write(&c, w->addr, w->val); }
            }
            clk = (ctrl & 0x18u) == 0x10u;
        }
        if (clk && (mask & 0x18u) != 0u && mm3_mmc3_clock(&c)) {
            irq(m, line);                             /* its writes come after: the loop meets them */
            g_timed = 0;
        }
    }
    while (i < m->nwrites) {
        const Mm3VideoWrite *w = &m->writes[i++];
        if (w->addr >= 0xC000u) { mm3_mmc3_write(&c, w->addr, w->val); }
    }
    m->regs.mapper.irq_counter = c.irq_counter;
    m->regs.mapper.irq_reload = c.irq_reload;
}

void mm5_machine_render(const Mm5Machine *m, uint8_t *out_rgba)
{
    static Mm3VideoLine lines[240];
    Mm3VideoRegs r = m->frame_regs;
    mm3_video_frame(&r, m->writes, m->nwrites, lines);
    mm3_video_render_ex(m->ciram, m->palette, &m->rom, lines, m->oam, m->spill.shown, m->spill.shown_n,
                        mm3_video_nolimit, out_rgba);
}

/* The frame ends (the port's picture, the pads) and the NMI comes. */
static void end_frame(Mm5Machine *m)
{
    finish_frame(m);
    m->irq_prev[0] = R(0x79);
    m->irq_prev78 = R(0x78);
    m->irq_prev[1] = R(0xA2);
    m->irq_prev[2] = R(0x7A);
    m->pads = m->io.frame != NULL ? m->io.frame(m->io.user, m) : 0u;
    m->frame_regs = m->regs;
    m->nwrites = 0u;
    nmi(m);
    if (m->line < LINE_THREAD) {
        m->line = LINE_THREAD;
        m->dot = 0u;
    }
}

/* ---- slot 1 ($DB46) ---------------------------------------------------------- */

/* $DBD1: palette animation X's step (its table Y from $DD01): the timer
 * against the rate, the frame, then three colours into palette $AB (and
 * the fade's copy), or the animation ended (a zero frame). */
static void palette_anim_step(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a, f;
    unsigned i;
    y = RD(0xDD01u + y);
    a = R(0x05F8u + x);
    R(0x05F8u + x) = (uint8_t)(a + 1u);
    if (a != RD(0xDD22u + y)) { return; }
    R(0x05F8u + x) = 0u;
    a = R(0x05F4u + x);
    R(0x05F4u + x) = (uint8_t)(a + 1u);
    if (a == RD(0xDD21u + y)) { R(0x05F4u + x) = 0u; }
    x = (uint8_t)(y + R(0x05F4u + x));
    f = RD(0xDD23u + x);
    if (f == 0u) {
        R(0x05F0u + R(0xAB)) = 0u;
        return;
    }
    x = (uint8_t)((uint8_t)(f << 1) + f + (f >> 7));    /* ASL, ADC with the ASL's carry */
    y = (uint8_t)(R(0xAB) << 2);
    R(0x00) = 3u;
    for (i = 0u; i < 3u; ++i) {
        R(0x0601u + y) = RD(0xDC26u + x);
        R(0x0621u + y) = RD(0xDC26u + x);
        ++y;
        ++x;
        --R(0x00);
    }
    ++R(0x01);
}

/* $DB6C: the four palette animations ($05F0-$05F3, $80 | id) and the CHR
 * animation ($05D0), unless a queue or a fade is running. */
static void animations(Mm5Machine *m)
{
    uint8_t x, y, a = (uint8_t)(R(0x19) | R(0x1A) | R(0x1B));
    mm5_lag_at(m, MM5_AT_SLOT1_TEST);
    if (a != 0u) { return; }
    R(0xAB) = 3u;
    R(0x01) = (uint8_t)(R(0x18) & 1u);
    mm5_lag_at(m, MM5_AT_SLOT1_READ);
    R(0x18) = 0u;
    do {
        a = R(0x05F0u + R(0xAB));
        if (a & 0x80u) { palette_anim_step(m, R(0xAB), (uint8_t)(a & 0x7Fu)); }
    } while ((int8_t)--R(0xAB) >= 0);
    mm5_lag_at(m, MM5_AT_SLOT1_PAL);
    R(0x18) = R(0x01);
    mm5_lag_at(m, MM5_AT_SLOT1_CHR);                  /* (the CHR animation's bank not yet stored) */
    a = R(0x05D0);
    if (!(a & 0x80u)) { return; }
    y = RD(0xDDB3u + (a & 0x7Fu));
    a = R(0x05D2);
    ++R(0x05D2);
    if (a != RD(0xDDBCu + y)) { return; }
    R(0x05D2) = 0u;
    a = R(0x05D1);
    ++R(0x05D1);
    if (a == RD(0xDDBBu + y)) { R(0x05D1) = 0u; }
    x = RD(0xDDBDu + y);
    R(0xEAu + x) = RD(0xDDBEu + (uint8_t)(y + R(0x05D1)));
}

/* $DB49: one pass of slot 1's loop -- $E4-$E7 rotated right, bit 1 of $E4
 * xor bit 1 of $E5 in -- to its yield. */
static void slot1_frame(Mm5Machine *m)
{
    uint8_t c;
    int x;
    R(0x00) = (uint8_t)(R(0xE4) & 2u);
    c = (uint8_t)(((R(0x00) ^ R(0xE5)) & 2u) != 0u);
    for (x = 0; x < 4; ++x) {
        uint8_t v = R(0xE4u + (unsigned)x);
        R(0xE4u + (unsigned)x) = (uint8_t)((v >> 1) | (c << 7));
        c = (uint8_t)(v & 1u);
    }
    animations(m);
}

void mm5_slot1_create(Mm5Machine *m)
{
    R(0x94) = 0xDBu;
    R(0x93) = 0x46u;
    R(0x86) = 0x46u;                                  /* $FEF3, A = 1: X = 4 */
    R(0x87) = 0xDBu;
    R(0x84) = 8u;
}

/* ---- the scheduler ($FEAB) --------------------------------------------------- */

/* Slot 1's turn ($FEC4): flag 2, its start ($FED8) or its resume, a pass to
 * its yield ($FF22: flag 1, timer 1, its stack pointer $AB). */
static void run_slot1(Mm5Machine *m)
{
    uint8_t f = R(0x84);
    R(0x91) = 1u;
    mm5_lag_at(m, MM5_AT_SLOT1_CUR);                  /* the NMI here: $91 stored, $84 not yet */
    R(0x84) = 2u;
    if (f == 8u) {
        R(0x93) = R(0x86);
        R(0x94) = R(0x87);
    }
    slot1_frame(m);
    R(0x93) = 1u;
    mm5_lag_at(m, MM5_AT_SLOT1_END);
    R(0x85) = 1u;
    R(0x84) = 1u;
    R(0x86) = 0xABu;
}

void mm5_wait(Mm5Machine *m, uint8_t n)
{
    uint8_t me = R(0x91), o = (uint8_t)(R(0x91) << 2);
    mm5_lag_count(m);
    mm5_lag_at(m, MM5_AT_WAIT);
    /* $FF24 for the slot at work ($91: 2 the main thread, 0 the game's):
     * its timer, flag 1, its stack pointer ($82,x: not held) */
    R(0x93) = n;
    R(0x81u + o) = n;
    R(0x80u + o) = 1u;
    for (;;) {
        /* $FEAB: from slot 0; slot 1 runs where it comes, the caller's slot
         * ends the wait (slot 0 reads the pads as it resumes, $FEEB) */
        unsigned s;
        R(0x90) = 0u;
        for (s = 0u; s < 4u; ++s) {
            if (R(0x80u + (s << 2)) >= 4u) { break; }
        }
        if (s == 4u) { end_frame(m); continue; }
        if (s == 1u) {
            if (mm5_lag_at(m, MM5_AT_SKIP1)) { continue; }   /* the NMI in the scan: it starts again from slot 0 */
            mm5_lag_at(m, MM5_AT_SLOT1);
            run_slot1(m);
            continue;
        }
        if (s != me || R(0x80u + (s << 2)) == 8u) { mm5_fault(m, 0x1FFEC4u); return; }
        R(0x91) = (uint8_t)s;
        R(0x80u + o) = 2u;
        if (s == 0u) { (void)mm5_joy(m); }
        return;
    }
}

void mm5_wait_frames(Mm5Machine *m, uint8_t x)
{
    do { mm5_wait(m, 1u); } while (--x != 0u);
}

void mm5_lag_count(Mm5Machine *m)
{
    unsigned i;
    while (m->lag_i < m->nlags && m->lags[m->lag_i].frame < m->frame) { ++m->lag_i; }
    for (i = m->lag_i; i < m->nlags && m->lags[i].frame == m->frame; ++i) {
        const Mm5Lag *l = &m->lags[i];
        if (l->place != MM5_LAG_COUNT) { continue; }
        if (l->arg != m->n2007) { return; }
        end_frame(m);                                 /* the next frame's pads from here on */
        return;
    }
}

int mm5_lag_at(Mm5Machine *m, uint8_t place)
{
    unsigned i;
    while (m->lag_i < m->nlags && m->lags[m->lag_i].frame < m->frame) { ++m->lag_i; }
    for (i = m->lag_i; i < m->nlags && m->lags[i].frame == m->frame; ++i) {
        if (m->lags[i].place == MM5_LAG_AT && m->lags[i].arg == place) {
            end_frame(m);
            return 1;
        }
    }
    return 0;
}

/* ---- reset ($FE00) ----------------------------------------------------------- */

void mm5_machine_reset(Mm5Machine *m, const Mm3Rom *rom, const Mm5Io *io)
{
    unsigned i;
    int x;
    memset(m, 0, sizeof *m);
    m->spawn_only = -1;
    m->rom = *rom;
    m->io = *io;
    mm3_mmc3_init_rom(&m->regs.mapper, &m->rom);
    m->audio.ram = m->ram;
    m->audio.prg = rom->prg;
    mm3_audio_layout(&m->audio, 5);
    m->line = LINE_THREAD;
    WR(0x2000, 0x08u);
    WR(0x2001, 0x00u);
    for (i = 0u; i < 16u; ++i) {                       /* $2006 pairs of $10 and $00 */
        uint8_t a = (i & 1u) ? 0x00u : 0x10u;
        WR(0x2006, a);
        WR(0x2006, a);
    }
    memset(m->ram, 0, sizeof m->ram);                  /* all eight pages */
    for (i = 0u; i < 8u; ++i) { R(0xDC + i) = 0x88u; }
    R(0xFE) = 0x18u;
    mm5_mirroring(m, 1u);
    for (x = 5; x >= 0; --x) {                         /* the CHR banks 0 */
        WR(0x8000, (uint8_t)x);
        WR(0x8001, 0u);
    }
    mm5_clear_oam(m, 0u);
    mm5_fill_nt(m, 0x20u, 0u, 0u);
    mm5_fill_nt(m, 0x28u, 0u, 0u);
    /* $FEF3, A = 2: the main thread ($DDE8) as slot 2, flag 8. */
    R(0x94) = 0xDDu;
    R(0x93) = 0xE8u;
    R(0x8A) = 0xE8u;
    R(0x8B) = 0xDDu;
    R(0x88) = 8u;
    R(0xE4) = 0x88u;
    R(0x9B) = 0x88u;
    R(0xFF) = 0x88u;
    WR(0x2000, 0x88u);
    R(0xBF) = 2u;
    R(0xB0) = 0x9Cu;
    R(0xBA) = 0x9Cu;
    /* The scheduler ($FEAB) starts it at once: flag 8 is a jump. */
    R(0x90) = 0u;
    R(0x91) = 2u;
    R(0x88) = 2u;
    R(0x93) = R(0x8A);
    R(0x94) = R(0x8B);
}
