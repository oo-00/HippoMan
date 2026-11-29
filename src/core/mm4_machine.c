/* mm4_machine.c -- the machine the lifted Mega Man 4 runs on.  See
 * mm4_machine.h; the routines are MM4's fixed bank ($3E/$3F), transcribed
 * from the refreshing-lemonade disassembly (third_party/mm4_rl), cited by
 * address. */
#include "core/mm4_machine.h"

#include <stdio.h>
#include <string.h>

#include "core/mm4_cpu.h"
#include "core/mm4_thread1.h"

#define LINE_NMI      (-21)           /* the NMI: taken on line 241 */
#define LINE_THREAD   (-2)            /* the game thread's writes: see mm3_machine.h */

#define IRQ_LO   0xC318u              /* the split handlers by index ($5D), lo and hi */
#define IRQ_HI   0xC324u
#define H_DONE   0xC30Eu              /* STA $E000: the IRQ off, then out */

/* ---- the bus ---------------------------------------------------------------- */

static int g_timed;                   /* in the NMI or an IRQ handler: see cycles() */

static void log_write(Mm4Machine *m, uint16_t addr, uint8_t v)
{
    if (m->nwrites < MM4_MAX_VIDEO_WRITES) {
        Mm3VideoWrite *w = &m->writes[m->nwrites++];
        w->line = m->line;
        w->dot = m->dot;
        w->addr = addr;
        w->val = v;
        w->thread = (uint8_t)!g_timed;
    } else if (!m->log_drop) {                        /* (the platform: no ROM lags; a long draw's log full, dropped) */
        mm4_fault(m, 0u);
    }
}

void mm4_fault(Mm4Machine *m, uint32_t where)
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

static void vram_write(Mm4Machine *m, uint8_t v)
{
    unsigned a = m->regs.v & 0x3FFFu;
    if (a >= 0x3F00u) {
        unsigned i = a & 0x1Fu;
        if ((i & 0x13u) == 0x10u) { i &= 0x0Fu; }
        m->palette[i] = v;
    } else if (a >= 0x2000u) {
        m->ciram[ciram_index(&m->regs.mapper, a)] = v;
    } else {                                           /* CHR-RAM, through the CHR banks */
        unsigned bank = mm3_mmc3_chr_bank(&m->regs.mapper, (a >> 10) & 7u) & 7u;
        m->chr[bank * 0x400u + (a & 0x3FFu)] = v;
    }
    m->regs.v = (uint16_t)((m->regs.v + ((m->regs.ctrl & 0x04u) ? 32u : 1u)) & 0x7FFFu);
}

uint8_t mm4_rd(Mm4Machine *m, uint16_t addr)
{
    if (addr < 0x2000u) { return m->ram[addr & 0x7FFu]; }
    if (addr >= 0x8000u) { return mm3_mmc3_read(&m->regs.mapper, &m->rom, addr); }
    if ((addr & 0xE007u) == 0x2002u) {
        m->regs.w = 0u;
        return 0x80u;
    }
    return 0u;
}

void mm4_wr(Mm4Machine *m, uint16_t addr, uint8_t v)
{
    if (addr < 0x2000u) {
        m->ram[addr & 0x7FFu] = v;
    } else if (addr < 0x4000u) {
        uint16_t r = (uint16_t)(0x2000u | (addr & 7u));
        if (r == 0x2007u) {
            vram_write(m, v);
        } else if (r == 0x2000u || r == 0x2001u || r == 0x2005u || r == 0x2006u) {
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

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define WR(a, v)  mm4_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]

static void cycles(Mm4Machine *m, unsigned c)
{
    unsigned d;
    if (!g_timed) { return; }
    d = m->dot + 3u * c;
    while (d >= 341u) { d -= 341u; ++m->line; }
    m->dot = (uint16_t)d;
}

#define TW(c, a, v) do { cycles(m, (c)); WR((a), (v)); } while (0)

/* ---- sound ------------------------------------------------------------------- */

/* $F6BE: the id into the ring at $DC if its slot is free; $00 = the caller's
 * X, $01 = the id.  $F6BC also stores it in $D9. */
void mm4_sfx(Mm4Machine *m, uint8_t id)
{
    R(0x01) = id;
    mm3_audio_sfx_queue(&m->audio, id);
}

void mm4_music(Mm4Machine *m, uint8_t id)
{
    R(0x01) = id;
    mm3_audio_music_queue(&m->audio, id);
}

/* The same with the caller's X, which $F6BE keeps in $00. */
void mm4_sfx_x(Mm4Machine *m, uint8_t id, uint8_t x)
{
    R(0x00) = x;
    mm4_sfx(m, id);
}

void mm4_music_x(Mm4Machine *m, uint8_t id, uint8_t x)
{
    R(0x00) = x;
    mm4_music(m, id);
}

/* ---- bank switching ---------------------------------------------------------- */

/* $FF37: R6 = $F5, R7 = $F6, the select byte kept in $F2 ($F3/$F4 the
 * banks); $F7 counts in, so an NMI meanwhile leaves the sound for after
 * ($F8, $FFAA).  The port's NMI comes only at a wait: never inside. */
void mm4_bankswitch(Mm4Machine *m)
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
    if (R(0xF8) != 0u) { mm4_fault(m, 0x3FFF59u); }
}

void mm4_prg(Mm4Machine *m, uint8_t lo, uint8_t hi)
{
    if (lo != 0u) { R(0xF5) = lo; }
    if (hi != 0u) { R(0xF6) = hi; }
    mm4_bankswitch(m);
}

/* ---- PPU helpers ------------------------------------------------------------- */

void mm4_nmi_off(Mm4Machine *m)
{
    R(0xFF) &= 0x11u;
    WR(0x2000, R(0xFF));
}

void mm4_nmi_on(Mm4Machine *m)
{
    R(0xFF) |= 0x80u;
    WR(0x2000, R(0xFF));
}

void mm4_render_off(Mm4Machine *m)
{
    ++R(0xEA);
    R(0xFE) = 0u;
    WR(0x2001, 0u);
}

void mm4_render_on(Mm4Machine *m)
{
    --R(0xEA);
    R(0xFE) = 0x18u;
    WR(0x2001, 0x18u);
}

/* $C3D5: A = the page to fill ($20+ a nametable: 4 pages of X, then its
 * attributes with Y; below $20 CHR, Y pages of X -- ASSUMED unused). */
void mm4_init_ppu(Mm4Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    unsigned n, i;
    R(0x00) = a;
    R(0x01) = x;
    R(0x02) = y;
    (void)RD(0x2002);
    WR(0x2000, R(0xFF) & 0xFEu);
    WR(0x2006, a);
    WR(0x2006, 0u);
    if (a < 0x20u) { mm4_fault(m, 0x3EC3F5u); }
    n = 4u;
    for (i = 0u; i < n * 256u; ++i) { WR(0x2007, x); }
    WR(0x2006, (uint8_t)(a + 3u));                      /* ADC #$02 with the CMP's carry set */
    WR(0x2006, 0xC0u);
    for (i = 0u; i < 0x40u; ++i) { WR(0x2007, y); }
    /* ~80 lines of the thread's time (mm3_machine.c's reasoning). */
    if (!g_timed && m->line >= LINE_THREAD) {
        unsigned cyc = n * 256u * 9u + 0x40u * 9u + 40u;
        unsigned d = (unsigned)m->dot + 3u * cyc;
        m->line = (int16_t)(m->line + (int16_t)(d / 341u));
        m->dot = (uint16_t)(d % 341u);
    }
}

/* $C421: the sprites from $97 on hidden ($97 = 4: all but sprite 0, which
 * is hidden too). */
void mm4_clear_oam(Mm4Machine *m)
{
    unsigned x = R(0x97);
    if (x == 4u) { R(0x0200) = 0xF8u; }
    for (; x < 256u; x += 4u) { R(0x0200u + x) = 0xF8u; }
}

/* $C438: object slots 1-23 emptied. */
void mm4_clear_slots(Mm4Machine *m)
{
    unsigned x;
    for (x = 0x17u; x != 0u; --x) {
        R(0x0300u + x) = 0u;
        R(0x05A0u + x) = 0u;
        R(0x05B8u + x) = 0u;
        R(0x0450u + x) = 0u;
        R(0x0438u + x) = 0xFFu;
    }
}

/* $C334: the queue at $0780 (address hi/lo, count-1, bytes; $80+ ends). */
static void screen_update(Mm4Machine *m, uint8_t x)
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

void mm4_screen_update_now(Mm4Machine *m)
{
    R(0x19) = 0u;
    screen_update(m, 0u);
}

/* $C37D: the pads, as MM3's _joy (the expansion port's bits read as 0). */
static void joy(Mm4Machine *m)
{
    uint8_t p1 = 0u, p2 = 0u;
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
        R(0x14u + (unsigned)x) = (uint8_t)((now ^ R(0x16u + (unsigned)x)) & now);
        R(0x16u + (unsigned)x) = now;
    }
    for (x = 3; x >= 0; --x) {
        uint8_t b = R(0x14u + (unsigned)x);
        if ((b & 0x0Cu) == 0x0Cu || (b & 0x03u) == 0x03u) { R(0x14u + (unsigned)x) = (uint8_t)(b & 0xF0u); }
    }
}

/* $C457 / $C451: the palette ($0620) faded out or in, 4 frames a step;
 * $64's bits (one per palette) keep a palette as it is. */
static void fade(Mm4Machine *m, uint8_t start, uint8_t step)
{
    R(0x0F) = start;
    R(0x0D) = step;
    R(0x0E) = 4u;
    for (;;) {
        int y;
        uint8_t keep = R(0x64), n;
        for (y = 0x1F; y >= 0; --y) { R(0x0600u + (unsigned)y) = R(0x0620u + (unsigned)y); }
        for (y = 0x1F; y >= 0; --y) {
            if ((y & 3) == 3) {
                int c = R(0x64) & 1u;
                R(0x64) = (uint8_t)(R(0x64) >> 1);
                if (c) { y -= 3; continue; }
            }
            {
                uint8_t v = (uint8_t)(R(0x0600u + (unsigned)y) - R(0x0F));
                R(0x0600u + (unsigned)y) = (v & 0x80u) ? 0x0Fu : v;
            }
        }
        R(0x18) = 0xFFu;
        R(0x64) = keep;
        for (n = R(0x0E); n != 0u; --n) { mm4_thread_wait(m); }
        R(0x0F) = (uint8_t)(R(0x0F) + R(0x0D));
        if (R(0x0F) == 0x50u || (R(0x0F) & 0x80u)) { break; }
    }
    R(0x64) = 0u;
}

void mm4_fade_out(Mm4Machine *m) { fade(m, 0x10u, 0x10u); }
void mm4_fade_in(Mm4Machine *m)  { fade(m, 0x30u, 0xF0u); }

/* ---- the NMI ($C000) --------------------------------------------------------- */

/* $FF5C (from $C127, or $FF37 when an NMI deferred it): the sound banks
 * in, the ring drained ($FF74) with the interrupted Y, a frame of the
 * driver, $F8 cleared, and $FF37 for $F5/$F6 back. */
static void sound_frame(Mm4Machine *m, uint8_t thread_y)
{
    WR(0x8000, 6u);
    WR(0x8001, 0x1Eu);
    WR(0x8000, 7u);
    WR(0x8001, 0x1Fu);
    R(0xEE) = thread_y;
    m->audio.apu_n = 0u;
    {
        uint8_t y = thread_y;
        unsigned i;
        for (i = 0u; i < m->nlags && m->lags[i].frame + 1u <= m->frame; ++i) {
            if (m->lags[i].place == MM4_LAG_AUDIO_Y && m->lags[i].frame + 1u == m->frame) { y = m->lags[i].slot; }
        }
        mm3_audio_nmi(&m->audio, y);
    }
    R(0xF8) = 0u;
    mm4_bankswitch(m);
}

static void nmi(Mm4Machine *m)
{
    int x;
    m->line = LINE_NMI;
    m->dot = 1u;
    g_timed = 1;
    ++m->frame;
    cycles(m, 15u + 16u + 3u);                        /* the interrupt, PHP..PHA, LDA $EA */
    if (R(0xEA) != 0u) {                              /* rendering off: only the IRQ */
        cycles(m, 2u + 3u + 3u + 2u + 3u + 3u);
        R(0x5C) = R(0xF1);
        R(0x5D) = 0u;
    } else {
        cycles(m, 3u + 3u);                           /* BEQ taken, LDA $9A */
        if (R(0x9A) != 0u) {                          /* a paused picture: no uploads */
            TW(2u + 3u + 2u + 4u, 0x2000, R(0xFF) & 0x78u);
            TW(2u + 4u, 0x2001, 0u);
            cycles(m, 3u);
        } else {
            uint8_t a;
            cycles(m, 3u + 30u);
            R(0x65) = R(0xFA);
            R(0x66) = R(0xFC);
            R(0x67) = R(0xFD);
            R(0x5C) = R(0xF1);
            R(0x5D) = a = R(0xF0);
            cycles(m, 2u);
            if (a == 3u) {
                cycles(m, 3u);
            } else {
                cycles(m, 2u + 2u);
                if (a == 6u) {
                    cycles(m, 3u);
                } else {
                    cycles(m, 2u + 2u);
                    if (a == 7u) { cycles(m, 3u); }
                    else { cycles(m, 2u + 2u); cycles(m, a < 9u ? 3u : 2u); }
                }
            }
            if (a == 3u || a == 6u || a == 7u || a >= 9u) {   /* a split's scroll: $69/$6A */
                cycles(m, 12u);
                R(0x66) = R(0x69);
                R(0x67) = R(0x6A);
            }
            TW(3u + 2u + 4u, 0x2000, R(0xFF) & 0x78u);
            TW(2u + 4u, 0x2001, 0u);
            cycles(m, 4u + 2u + 4u + 513u);           /* $2003, the OAM DMA */
            WR(0x4014, 0x02u);
            cycles(m, 3u);
            if (R(0x19) != 0u) { cycles(m, 2u + 6u + 2u + 3u); mm4_screen_update_now(m); }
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
            if (R(0x18) != 0u) {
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
            } else {
                cycles(m, 3u);
            }
        }
        /* $C0B7: the scroll, the mask, the control. */
        cycles(m, 4u);
        (void)RD(0x2002);
        TW(3u + 4u, 0x2005, R(0x66));
        TW(3u + 4u, 0x2005, R(0x65));
        TW(3u + 4u, 0x2001, R(0xFE));
        TW(3u + 2u + 3u + 4u, 0x2000, (R(0x67) & 3u) | R(0xFF));
    }
    /* $C0D2: the IRQ for the frame's split, handler by $5D. */
    TW(3u + 4u, 0xC000, R(0x5C));
    TW(4u, 0xC001, R(0x5C));
    TW(3u + 5u, 0xE000u + R(0x9B), R(0x5C));
    if (R(0x9B) != 0u) {
        R(0x9C) = RD(IRQ_LO + R(0x5D));
        R(0x9D) = RD(IRQ_HI + R(0x5D));
    }
    g_timed = 0;
    ++R(0x92);
    R(0x90) = 0xFFu;
    for (x = 0; x < 16; x += 4) {
        if (R(0x80u + (unsigned)x) == 1u && --R(0x81u + (unsigned)x) == 0u) { R(0x80u + (unsigned)x) = 4u; }
    }
    /* The RTI goes to $C127, which calls $FF5C on the way back: the sound
     * banks in, the ring drained ($FF74), a frame of the driver, then
     * $FF37 puts $F5/$F6 back.  $ED/$EE keep the interrupted X/Y. */
    if (R(0xF7) != 0u) { ++R(0xF8); return; }
    sound_frame(m, m->thread_y);
}

/* ---- the IRQ ($C149) --------------------------------------------------------- */

#define IW(n, a, v) do { cycles(m, (n)); WR((a), (v)); } while (0)

static void irq_next(Mm4Machine *m, uint16_t h)
{
    R(0x9C) = (uint8_t)(h & 0xFFu);
    R(0x9D) = (uint8_t)(h >> 8);
}

static void irq(Mm4Machine *m, int line)
{
    uint16_t h;
    m->line = (int16_t)line;
    m->dot = 260u;
    g_timed = 1;
    cycles(m, 5u + 7u + 16u);
    IW(4u, 0xE000, 0u);
    IW(4u, 0xE001, 0u);
    cycles(m, 5u);                                    /* JMP ($009C) */
    h = (uint16_t)(R(0x9C) | (R(0x9D) << 8));
    if (h != H_DONE && h != 0xC242u) {                /* every handler but these two reads $2002 first */
        if (h == 0xC252u) { cycles(m, 2u); }          /* (its CLC before) */
        (void)RD(0x2002);
    }
    switch (h) {
    case 0xC158:                                      /* the menu: its nametable ($2880) below the line */
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x28u);
        IW(2u + 4u, 0x2006, 0x80u);
        IW(3u + 4u, 0x2005, R(0x5E));
        IW(2u + 4u, 0x2005, 0u);
        IW(3u + 2u + 4u, 0x2000, R(0xFF) | 2u);
        IW(2u + 2u + 3u + 4u, 0xC000, (uint8_t)(0xBEu - R(0x5C)));
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC189u);
        return;
    case 0xC189:
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x23u);
        IW(2u + 4u, 0x2006, 0x00u);
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        IW(3u + 2u + 4u, 0x2000, R(0xFF) & 0xFCu);
        cycles(m, 3u);
        break;
    case 0xC1A8:
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x21u);
        IW(2u + 4u, 0x2006, 0x00u);
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        IW(2u + 2u + 3u + 4u, 0xC000, (uint8_t)(0xA0u - R(0x5C)));
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC1D0u);
        return;
    case 0xC1D0:
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x22u);
        IW(2u + 4u, 0x2006, 0x80u);
        IW(3u + 3u + 4u, 0x2005, R(0x66));            /* JMP $C202 */
        IW(3u + 4u, 0x2005, R(0x65));
        cycles(m, 3u);
        break;
    case 0xC1E0:                                      /* $2280 (BNE into $C23C) */
    case 0xC235:                                      /* $2240 */
        cycles(m, 4u);
        IW(2u + 2u + (h == 0xC1E0u ? 3u : 0u) + 4u, 0x2006, 0x22u);
        IW(4u, 0x2006, h == 0xC1E0u ? 0x80u : 0x40u);
        IW(3u + 4u, 0x2000, R(0xFF));
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        cycles(m, 3u);
        break;
    case 0xC242:                                      /* (the second half of $C235's, by $C281) */
        IW(3u + 4u, 0x2000, R(0xFF));
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        cycles(m, 3u);
        break;
    case 0xC1E9:                                      /* from row $2300 + the scroll's column */
    case 0xC20F: {                                    /* ... $21E0 + */
        uint8_t col = (uint8_t)(((R(0x66) >> 3) & 0x1Fu) | (h == 0xC1E9u ? 0x00u : 0xE0u));
        cycles(m, 4u);
        IW(3u + 2u + 2u + 2u + 2u + 2u + 2u + 4u, 0x2006, h == 0xC1E9u ? 0x23u : 0x21u);
        IW(4u, 0x2006, col);
        IW(3u + 4u, 0x2000, R(0xFF));
        IW(3u + 4u, 0x2005, R(0x66));
        IW(3u + 4u, 0x2005, R(0x65));
        cycles(m, 3u);
        break;
    }
    case 0xC252: {                                    /* the scroll negated (16-bit), $C281 next */
        unsigned neg = (0x10000u - ((unsigned)R(0x66) | ((unsigned)R(0x67) << 8))) & 0xFFFFu;
        cycles(m, 4u);
        IW(3u + 2u + 2u + 4u, 0x2005, (uint8_t)neg);
        IW(2u + 4u, 0x2005, 0u);
        IW(3u + 2u + 2u + 2u + 3u + 4u, 0x2000, (uint8_t)(((neg >> 8) & 1u) | R(0xFF)));
        IW(2u + 4u, 0xC000, 0x4Fu);
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC281u);
        return;
    }
    case 0xC281:
        cycles(m, 4u);
        IW(3u + 4u, 0x2005, R(0x66));
        IW(3u + 3u + 4u, 0x2000, R(0xFF) | R(0x67));
        IW(2u + 4u, 0xC000, 0x2Fu);
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC242u);
        return;
    case 0xC2A0:
    case 0xC2BF:
        cycles(m, 4u);
        IW(2u + 2u + 4u, 0x2006, h == 0xC2A0u ? 0x28u : 0x23u);
        IW(4u, 0x2006, 0x00u);
        IW(3u + (h == 0xC2A0u ? 2u : 0u) + 4u, 0x2000, h == 0xC2A0u ? (R(0xFF) | 1u) : R(0xFF));
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        cycles(m, 3u);
        break;
    case 0xC2DC:
        cycles(m, 4u);
        IW(3u + 4u, 0x2000, R(0xFF));
        IW(3u + 4u, 0x2005, R(0xFC));
        IW(3u + 4u, 0x2005, R(0xFA));
        IW(2u + 4u, 0xC000, 0x28u);
        cycles(m, 2u + 3u + 2u + 3u + 3u);
        irq_next(m, 0xC2FEu);
        return;
    case 0xC2FE:
        cycles(m, 4u);
        IW(3u + 4u, 0x2000, R(0xFF));
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        break;
    case H_DONE:
        break;
    default:
        mm4_fault(m, 0x3E0000u | h);                  /* a handler not lifted */
        break;
    }
    IW(4u, 0xE000, 0u);                               /* $C30E */
}

static void finish_frame(Mm4Machine *m)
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

void mm4_machine_render(const Mm4Machine *m, uint8_t *out_rgba)
{
    static Mm3VideoLine lines[240];
    Mm3VideoRegs r = m->frame_regs;
    mm3_video_frame(&r, m->writes, m->nwrites, lines);
    mm3_video_render_ex(m->ciram, m->palette, &m->rom, lines, m->oam, m->spill.shown, m->spill.shown_n,
                        mm3_video_nolimit, out_rgba);
}

/* ---- threads ----------------------------------------------------------------- */

/* The scheduler's round after an NMI ($FEA8): thread 0 ready (flag 4) runs
 * (flag 2), the pads read first since it is thread 0 ($FEE5). */
static void resume_thread0(Mm4Machine *m)
{
    R(0x90) = 0u;
    if (R(0x80) < 4u) { mm4_fault(m, 0x3FFEBEu); return; }
    R(0x91) = 0u;
    R(0x80) = 2u;
    joy(m);
}

/* Thread 1's yield at its pass's end ($C506 -> $FF1C). */
static void thread1_yield(Mm4Machine *m)
{
    R(0x93) = 1u;
    R(0x85) = 1u;
    R(0x84) = 1u;
}

/* The lag entry that cuts thread 1's pass this frame, if any. */
static const Mm4Lag *t1_cut_here(const Mm4Machine *m)
{
    unsigned i;
    for (i = 0u; i < m->nlags && m->lags[i].frame <= m->frame; ++i) {
        if (m->lags[i].frame == m->frame && m->lags[i].place == MM4_LAG_T1) { return &m->lags[i]; }
    }
    return NULL;
}

/* Thread 1's pass run by mm4_cpu from where it is: to the cut `l` (its PC
 * and registers; 1 when reached), or to its end ($C506's yield, or through
 * $FF1C to $FF34).  $FF37 finding a deferred sound ($FF59 -> $FF5C) plays
 * it here, as the C does, and goes on at $FF37. */
static int t1_interpret(Mm4Machine *m, const Mm4Lag *l)
{
    Mm4Cpu *c = &m->t1;
    unsigned n;
    for (n = 0u; n < 100000u; ++n) {
        if (l != NULL && c->pc == l->pc &&
            (c->a == l->a || (c->pc >= 0xC4D9u && c->pc <= 0xC4DDu)) &&
            (c->x == l->xr || c->pc == 0xC4D9u) && (c->y == l->yr || c->pc <= 0xC4DBu) &&
            (c->p & ((c->pc >= 0xC4D9u && c->pc < 0xC4EAu) ? 0x82u : 0x83u)) ==
            (l->p & ((c->pc >= 0xC4D9u && c->pc < 0xC4EAu) ? 0x82u : 0x83u))) {   /* (V, C before $C4E9's CLC, and A, X,
                                                                                      Y before $C4D9's loads: whatever came
                                                                                      before the pass) */
            return 1;
        }
        if (c->pc == 0xC506u && (l == NULL || ((l->pc < 0xFF1Cu || l->pc > 0xFF34u) &&
                                               (l->pc < 0xFF0Fu || l->pc > 0xFF14u)))) {
            thread1_yield(m);                          /* (a cut in the yield: through it) */
            return 0;
        }
        if (c->pc == 0xFF34u) { return 0; }
        if (c->pc == 0xFF5Cu) {
            if (R(0xF7) != 0u) { mm4_fault(m, 0x3FFF5Cu); return 0; }
            R(0xED) = c->x;
            sound_frame(m, c->y);
            c->pc = 0xFF57u;                           /* its JMP $FF37 was sound_frame's switch: on at the $F8 test */
            continue;
        }
        if (mm4_cpu_step(m, c) != 0) { mm4_fault(m, 0x3E0000u | c->pc); return 0; }
    }
    mm4_fault(m, 0x3EC4D9u);
    return 0;
}

/* Thread 1's turn: after thread 0's yield, when ready ($84 = 4, or 8 for
 * its first run), one pass of its loop ($C4D9-$C509) to its yield -- or,
 * when the ROM's NMI came part way through it (MM4_LAG_T1), the pass to
 * that place (mm4_cpu.h), the rest after the NMI (t1_finish). */
static void run_thread1(Mm4Machine *m)
{
    uint8_t f = R(0x84);
    const Mm4Lag *l;
    if (f < 4u) { return; }
    l = t1_cut_here(m);
    if (l != NULL && l->pc >= 0xFEA5u && l->pc <= 0xFEBEu) {
        return;                                        /* not reached: $FEBE reads the NMI's $90 = $FF, thread 0 first */
    }
    R(0x90) = 0u;
    R(0x91) = 1u;
    R(0x84) = 2u;
    if (f == 8u) {
        R(0x93) = R(0x86);
        R(0x94) = R(0x87);
    }
    if (l == NULL) {
        mm4_thread1_frame(m);
        thread1_yield(m);                              /* $FF1C */
        return;
    }
    m->t1.pc = 0xC4D9u;
    m->t1.sp = 0x7Fu;
    m->t1_cut = 1;
    if ((l->pc >= 0xFEA5u && l->pc <= 0xFEECu) || l->pc == 0xC509u || l->pc == 0xC4D9u) {
        return;                                        /* the scheduler still switching (or its JMP $C4D9, or at
                                                          $C4D9 itself, P5): the whole pass after */
    }
    if (!t1_interpret(m, l)) { m->t1_cut = 0; mm4_fault(m, 0x3E0000u | l->pc); }
}

/* After the NMI: thread 1's cut pass finished (the NMI returns into it). */
static void t1_finish(Mm4Machine *m)
{
    if (!m->t1_cut) { return; }
    m->t1_cut = 0;
    if (m->t1.pc == 0xC4D9u) {                         /* not begun: the C's pass */
        mm4_thread1_frame(m);
        thread1_yield(m);
        return;
    }
    (void)t1_interpret(m, NULL);
}

void mm4_thread1_create(Mm4Machine *m)
{
    R(0x94) = 0xC4u;
    R(0x93) = 0xD6u;
    R(0x86) = 0xD6u;                                  /* $FEED, A = 1: X = 4 */
    R(0x87) = 0xC4u;
    R(0x84) = 8u;
}

/* A lag of `place` at this frame? */
static int lag_here(const Mm4Machine *m, uint8_t place)
{
    unsigned i;
    for (i = 0u; i < m->nlags && m->lags[i].frame <= m->frame; ++i) {
        if (m->lags[i].frame == m->frame && m->lags[i].place == place) { return 1; }
    }
    return 0;
}

void mm4_thread_wait(Mm4Machine *m)
{
    /* $FF1C for thread 0 ($91 = 0) */
    R(0x93) = 1u;
    if (lag_here(m, MM4_LAG_WAIT)) {
        /* The ROM's NMI came in this yield, before $80 = 1: a full NMI
         * that does not count thread 0 down; the yield done, thread 1's
         * turn is the next frame's, and thread 0 waits for the NMI after. */
        finish_frame(m);
        m->pads = m->io.frame != NULL ? m->io.frame(m->io.user, m) : 0u;
        m->frame_regs = m->regs;
        m->nwrites = 0u;
        nmi(m);
        t1_finish(m);
        if (m->line < LINE_THREAD) {
            m->line = LINE_THREAD;
            m->dot = 0u;
        }
    }
    R(0x81) = 1u;
    R(0x80) = 1u;
    R(0x90) = 0u;
    run_thread1(m);
    finish_frame(m);
    m->pads = m->io.frame != NULL ? m->io.frame(m->io.user, m) : 0u;
    m->frame_regs = m->regs;
    m->nwrites = 0u;
    nmi(m);
    t1_finish(m);
    resume_thread0(m);
    if (m->line < LINE_THREAD) {
        m->line = LINE_THREAD;
        m->dot = 0u;
    }
}

void mm4_lag(Mm4Machine *m, uint8_t place, uint8_t slot)
{
    unsigned i;
    for (i = 0u; i < m->nlags && m->lags[i].frame <= m->frame; ++i) {
        const Mm4Lag *l = &m->lags[i];
        if (l->frame != m->frame || l->place == MM4_LAG_AUDIO_Y || l->place == MM4_LAG_IRQ_STALE ||
            l->place == MM4_LAG_T1) { continue; }
        if (l->place == MM4_LAG_LOGIC) {
            if (place != MM4_LAG_DRAW || slot != 0xFEu) { return; }
        } else if (l->place != place || l->slot != slot) {
            return;
        }
        finish_frame(m);
        if (m->io.frame != NULL) { (void)m->io.frame(m->io.user, m); }
        m->frame_regs = m->regs;
        m->nwrites = 0u;
        nmi(m);
        if (m->line < LINE_THREAD) {
            m->line = LINE_THREAD;
            m->dot = 0u;
        }
        return;
    }
}

void mm4_lag_oam(Mm4Machine *m)
{
    unsigned i;
    for (i = 0u; i < m->nlags && m->lags[i].frame <= m->frame; ++i) {
        const Mm4Lag *l = &m->lags[i];
        if (l->frame != m->frame || l->place != MM4_LAG_OAM) { continue; }
        if (l->slot != m->ram[0x96] || l->pc != m->ram[0x97] || l->p != 0u) { return; }
        finish_frame(m);
        if (m->io.frame != NULL) { (void)m->io.frame(m->io.user, m); }
        m->frame_regs = m->regs;
        m->nwrites = 0u;
        nmi(m);
        if (m->line < LINE_THREAD) {
            m->line = LINE_THREAD;
            m->dot = 0u;
        }
        return;
    }
}

/* An NMI in an HP bar's loop ($DF21-$DF55): the lag's sprite k at step
 * `step` of its stores (tools/mm3_statecmp.py: 7 before $03 is set, 0 the
 * loop's top, 1 its attributes, 2 its X, 3 its Y, 4 $00, 5 its tile, 6 $03
 * lowered), $96/$97 as the draw has them. */
void mm4_lag_bar(Mm4Machine *m, uint8_t k, uint8_t step)
{
    unsigned i;
    for (i = 0u; i < m->nlags && m->lags[i].frame <= m->frame; ++i) {
        const Mm4Lag *l = &m->lags[i];
        if (l->frame != m->frame || l->place != MM4_LAG_OAM) { continue; }
        if (l->p != 1u || l->slot != m->ram[0x96] || l->pc != m->ram[0x97] || l->a != k || l->xr != step) { return; }
        finish_frame(m);
        if (m->io.frame != NULL) { (void)m->io.frame(m->io.user, m); }
        m->frame_regs = m->regs;
        m->nwrites = 0u;
        nmi(m);
        if (m->line < LINE_THREAD) {
            m->line = LINE_THREAD;
            m->dot = 0u;
        }
        return;
    }
}

void mm4_thread_timer(Mm4Machine *m, uint8_t x)
{
    do { mm4_thread_wait(m); } while (--x != 0u);
}

/* ---- reset ($FE00) ----------------------------------------------------------- */

void mm4_machine_reset(Mm4Machine *m, const Mm3Rom *rom, const Mm4Io *io)
{
    unsigned i;
    int x;
    memset(m, 0, sizeof *m);
    m->spawn_only = -1;
    m->ac = -1;
    m->rom = *rom;
    m->rom.chr = m->chr;
    /* CHR-RAM's power-on contents are undefined; fceux fills it 00 x 4,
     * FF x 4, and the parity runs hold the port to fceux. */
    for (i = 0u; i < sizeof m->chr; ++i) { m->chr[i] = (uint8_t)((i & 4u) ? 0xFFu : 0x00u); }
    m->io = *io;
    mm3_mmc3_init_rom(&m->regs.mapper, &m->rom);
    m->audio.ram = m->ram;
    m->audio.prg = rom->prg;
    mm3_audio_layout(&m->audio, 4);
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
    WR(0xA000, 1u);
    R(0xF5) = 0x3Cu;
    R(0xF6) = 0x3Du;
    mm4_bankswitch(m);
    for (x = 5; x >= 0; --x) {
        WR(0x8000, (uint8_t)x);
        WR(0x8001, RD(0xFFADu + (unsigned)x));        /* the CHR banks */
    }
    mm4_clear_oam(m);
    mm4_init_ppu(m, 0x20u, 0u, 0u);
    mm4_init_ppu(m, 0x24u, 0u, 0u);
    /* $FEED, A = 0: the main thread ($C50C) as thread 0, flag 8. */
    R(0x94) = 0xC5u;
    R(0x93) = 0x0Cu;
    R(0x82) = 0x0Cu;
    R(0x83) = 0xC5u;
    R(0x80) = 8u;
    R(0xFF) = 0x88u;
    /* The scheduler ($FEA5) starts it at once: flag 8 is a jump. */
    R(0x90) = 0u;
    R(0x91) = 0u;
    R(0x80) = 2u;
    R(0x93) = R(0x82);
    R(0x94) = R(0x83);
}
