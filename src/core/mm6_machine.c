/* mm6_machine.c -- the machine the lifted Mega Man 6 runs on.  See
 * mm6_machine.h; the routines are MM6's fixed bank ($3E/$3F), transcribed
 * from the refreshing-lemonade disassembly (third_party/mm6_rl), cited by
 * address. */
#include "core/mm6_machine.h"

#include <stdio.h>
#include <string.h>


#define LINE_NMI      (-21)           /* the NMI: taken on line 241 */
#define LINE_THREAD   (-2)            /* the threads' writes: see mm3_machine.h */

/* ---- the bus ---------------------------------------------------------------- */

static int g_timed;                   /* in the NMI: see cycles() */

static void log_write(Mm6Machine *m, uint16_t addr, uint8_t v)
{
    if (m->nwrites < MM6_MAX_VIDEO_WRITES) {
        Mm3VideoWrite *w = &m->writes[m->nwrites++];
        w->line = m->line;
        w->dot = m->dot;
        w->addr = addr;
        w->val = v;
        w->thread = (uint8_t)!g_timed;
    } else if (!m->log_drop) {                        /* (the platform: no ROM lags; a long draw's log full, dropped) */
        mm6_fault(m, 0u);
    }
}

void mm6_fault(Mm6Machine *m, uint32_t where)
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

static void vram_write(Mm6Machine *m, uint8_t v)
{
    unsigned a = m->regs.v & 0x3FFFu;
    if (a >= 0x3F00u) {
        unsigned i = a & 0x1Fu;
        if ((i & 0x13u) == 0x10u) { i &= 0x0Fu; }
        m->palette[i] = (uint8_t)(v & 0x3Fu);          /* six bits kept */
    } else if (a >= 0x2000u) {
        m->ciram[ciram_index(&m->regs.mapper, a)] = v;
    } else {                                           /* CHR-RAM, through the CHR banks */
        unsigned bank = mm3_mmc3_chr_bank(&m->regs.mapper, (a >> 10) & 7u) & 7u;
        m->chr[bank * 0x400u + (a & 0x3FFu)] = v;
    }
    m->regs.v = (uint16_t)((m->regs.v + ((m->regs.ctrl & 0x04u) ? 32u : 1u)) & 0x7FFFu);
}

uint8_t mm6_rd(Mm6Machine *m, uint16_t addr)
{
    if (addr < 0x2000u) { return m->ram[addr & 0x7FFu]; }
    if (addr >= 0x8000u) { return mm3_mmc3_read(&m->regs.mapper, &m->rom, addr); }
    if ((addr & 0xE007u) == 0x2002u) {
        m->regs.w = 0u;
        return 0x80u;
    }
    return 0u;
}

void mm6_wr(Mm6Machine *m, uint16_t addr, uint8_t v)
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

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define WR(a, v)  mm6_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]
#define STK(s)    m->ram[0x100u + (uint8_t)(s)]

static void cycles(Mm6Machine *m, unsigned c)
{
    unsigned d;
    if (!g_timed) { return; }
    d = m->dot + 3u * c;
    while (d >= 341u) { d -= 341u; ++m->line; }
    m->dot = (uint16_t)d;
}

#define TW(c, a, v) do { cycles(m, (c)); WR((a), (v)); } while (0)

/* ---- bank switching ---------------------------------------------------------- */

/* $CB91: R6 = A; the old $4A/$4B go on the stack under the return address
 * (the caller's stack two bytes deeper), $17/$18 keep A/X. */
void mm6_bank_push(Mm6Machine *m, uint8_t a, uint8_t x)
{
    uint8_t s = m->sp;                                /* the caller's, before its JSR */
    R(0x17) = a;
    R(0x18) = x;
    STK(s - 1u) = R(0x4A);
    STK(s) = R(0x4B);
    m->sp = (uint8_t)(s - 2u);
    R(0x4C) = 6u;
    WR(0x8000, 6u);
    R(0x4A) = a;
    WR(0x8001, a);
}

/* $CBE9: the banks the matching $CB91 kept, back ($17/$18 = A/X). */
uint8_t mm6_bank_pop(Mm6Machine *m, uint8_t a, uint8_t x)
{
    uint8_t s = m->sp;
    R(0x17) = a;
    R(0x18) = x;
    R(0x4C) = 6u;
    WR(0x8000, 6u);
    R(0x4A) = STK(s + 1u);
    WR(0x8001, R(0x4A));
    R(0x4C) = 7u;
    WR(0x8000, 7u);
    R(0x4B) = STK(s + 2u);
    WR(0x8001, R(0x4B));
    m->sp = (uint8_t)(s + 2u);
    return R(0x18);
}

void mm6_bank_pair(Mm6Machine *m, uint8_t y)
{
    R(0x4C) = 6u;
    WR(0x8000, 6u);
    R(0x4A) = y;
    WR(0x8001, y);
    ++y;
    R(0x4B) = y;
    R(0x4C) = 7u;
    WR(0x8000, 7u);
    WR(0x8001, y);
}

void mm6_bank_r7(Mm6Machine *m, uint8_t a)
{
    R(0x4B) = a;
    R(0x4C) = 7u;
    WR(0x8000, 7u);
    WR(0x8001, a);
}

/* $CB28 (with $CB63): the byte after the JSR at `site` ($11) picks the bank
 * pair ($CB5F by its top two bits) and, through the pair's own table at
 * $8000, the routine. */
void mm6_far(Mm6Machine *m, uint16_t site, Mm6Regs *r)
{
    uint8_t s = m->sp, bank, i, a = r->a, x = r->x, y = r->y;
    uint16_t ret = (uint16_t)(site + 2u), target;
    R(0x15) = a;
    R(0x16) = x;
    STK(s - 2u) = R(0x10);                            /* PHA $10 */
    R(0x10) = (uint8_t)(s - 3u);
    /* $CB63 */
    R(0x00) = STK(s - 2u);
    R(0x01) = (uint8_t)(s - 3u);
    R(0x02) = y;
    R(0x08) = (uint8_t)ret;
    R(0x09) = (uint8_t)(ret >> 8);
    R(0x11) = RD(ret + 1u);
    ++ret;
    STK(s - 1u) = (uint8_t)ret;
    STK(s) = (uint8_t)(ret >> 8);
    bank = RD(0xCB5Fu + (R(0x11) >> 6));
    m->sp = (uint8_t)(s - 3u);
    mm6_bank_push(m, bank, bank);                     /* sp s-5 */
    mm6_bank_r7(m, (uint8_t)(bank + 1u));
    /* JSR $8000: the pair's dispatcher (PHA, STX $16, the table, PLA) */
    R(0x16) = x;
    if (bank == 0x3Cu) {
        i = R(0x11);
        R(0x08) = RD(0x8015u + i);
        R(0x09) = RD(0x8019u + i);
    } else if (bank == 0x3Au) {
        i = (uint8_t)(R(0x11) & 0x3Fu);
        R(0x08) = RD(0x8018u + i);
        R(0x09) = RD(0x8025u + i);
    } else {
        mm6_fault(m, (uint32_t)bank << 16 | 0x8000u);
        return;
    }
    target = (uint16_t)(R(0x08) | (R(0x09) << 8));
    m->sp = (uint8_t)(s - 7u);
    mm6_far_body(m, (uint32_t)(target >= 0xA000u ? (uint8_t)(bank + 1u) : bank) << 16 | target, r);
    m->sp = (uint8_t)(s - 5u);
    r->x = mm6_bank_pop(m, r->a, r->x);               /* sp s-3 */
    R(0x15) = r->a;
    R(0x16) = r->x;
    R(0x10) = STK(s - 2u);
    m->sp = s;
}

/* ---- sound ------------------------------------------------------------------- */

/* $C8B2: A into the ring at $B0 ($D9 the write index), $DA = the caller's X. */
static void sound_queue(Mm6Machine *m, uint8_t id, uint8_t x)
{
    mm3_audio_queue16(&m->audio, id, x);
}

/* $C8C1: the sound banks in, one id from the ring, a frame of the driver,
 * the banks back ($4A/$4B, and the select $4C). */
static void sound_frame(Mm6Machine *m, uint8_t y)
{
    WR(0x8000, 6u);
    WR(0x8001, 0x34u);
    WR(0x8000, 7u);
    WR(0x8001, 0x35u);
    m->audio.apu_n = 0u;
    mm3_audio_nmi16(&m->audio, y);
    WR(0x8000, 6u);
    WR(0x8001, R(0x4A));
    WR(0x8000, 7u);
    WR(0x8001, R(0x4B));
    WR(0x8000, R(0x4C));
}

/* $C88D: the random number ($DF-$E2): bit 1 of $DF xor bit 1 of $E0 into
 * a right rotation of the four ($E1 is the scratch the xor used, then
 * rotated too); then $DF += $F3 and the carry out. */
void mm6_random(Mm6Machine *m)
{
    unsigned c, x;
    R(0xE1) = (uint8_t)(R(0xDF) & 2u);
    c = ((R(0xE0) & 2u) ^ R(0xE1)) != 0u;
    for (x = 0u; x < 4u; ++x) {
        uint8_t v = R(0xDFu + x);
        R(0xDFu + x) = (uint8_t)((v >> 1) | (c << 7));
        c = v & 1u;
    }
    R(0xDF) = (uint8_t)(R(0xDF) + R(0xF3) + c);
}

/* ---- the NMI's uploads ------------------------------------------------------- */

/* $C69E: the palette ($0360 less the fade $48, $0F below black). */
static void palette_upload(Mm6Machine *m)
{
    unsigned x;
    if (R(0x46) == 0u) { return; }
    (void)RD(0x2002);
    TW(8u, 0x2006, 0x3Fu);
    TW(6u, 0x2006, 0x00u);
    for (x = 0u; x < 0x20u; ++x) {
        uint8_t a = (uint8_t)(R(0x0360u + x) - R(0x48));
        TW(16u, 0x2007, (a & 0x80u) ? 0x0Fu : a);
    }
    TW(6u, 0x2006, 0x3Fu);
    TW(6u, 0x2006, 0x00u);
    TW(4u, 0x2006, 0x00u);
    TW(4u, 0x2006, 0x00u);
    R(0x46) = 0u;
}

/* $C6D7: the queue at $0780 up to $47: [count, bit 7 = down the column]
 * [address hi, lo] [bytes]. */
void mm6_ppu_queue(Mm6Machine *m)
{
    uint8_t x = 0u;
    if (R(0x47) == 0u) { return; }
    (void)RD(0x2002);
    do {
        uint8_t a = R(0x0780u + x), y;
        TW(8u, 0x2000, (a & 0x80u) ? 4u : 0u);
        y = (uint8_t)(a & 0x7Fu);
        ++x;
        TW(8u, 0x2006, R(0x0780u + x));
        ++x;
        TW(8u, 0x2006, R(0x0780u + x));
        ++x;
        do {
            TW(14u, 0x2007, R(0x0780u + x));
            ++x;
        } while (--y != 0u);
    } while (x != R(0x47));
    R(0x47) = 0u;
}

/* $C79C: a chunk of thread 3's CHR upload: $87 & 3 tiles (4 if 0) from
 * ($83) in bank $8A to $85/$86; $88 = the tiles, $89 = the bytes. */
static void chr_chunk(Mm6Machine *m)
{
    uint8_t x, y = 0u;
    unsigned src;
    if (R(0x84) == 0u) { return; }
    (void)RD(0x2002);
    TW(8u, 0x2006, R(0x86));
    TW(6u, 0x2006, R(0x85));
    TW(6u, 0x8000, 6u);
    TW(6u, 0x8001, R(0x8A));
    x = (uint8_t)(R(0x87) & 3u);
    R(0x88) = RD(0xC7DAu + x);
    x = RD(0xC7D6u + x);
    TW(12u, 0x2000, 0u);
    src = (unsigned)R(0x83) | ((unsigned)R(0x84) << 8);
    do {
        TW(14u, 0x2007, RD(src + y));
        ++y;
    } while (--x != 0u);
    R(0x89) = y;
}

/* $C7DE: the stage's row ($60 = $68: 32 tiles along $5D/$5C, then 8
 * attribute bytes from $0300 + $6A & $F8 to $5F/$5E) or column ($60 = $76:
 * $1E - $6C tiles down from $07B0 + $5B & 3, then the column's attribute
 * bytes, $0300 + $6A every 8, each to $5F/$5E + 8n) from the buffers
 * $D1FB/$D31E built.  Run by the NMI, and directly by the stage's first
 * screen ($DC66). */
void mm6_ppu_column(Mm6Machine *m)
{
    uint8_t a = R(0x60), x, y;
    cycles(m, 3u + 2u);
    if (a == 0u) { return; }
    x = 0u;
    R(0x60) = x;
    if (a == 0x68u) {
        (void)RD(0x2002);
        TW(2u + 3u + 2u + 2u + 4u + 2u, 0x2000, 0u);
        TW(2u + 3u + 4u, 0x2006, R(0x5D));
        TW(3u + 2u, 0x2006, (uint8_t)(R(0x5C) & 0xE0u));
        y = 0x20u;
        do {
            TW(4u, 0x2007, R(0x07B0u + x));
            ++x;
            cycles(m, 2u + 2u + 3u);
        } while (--y != 0u);
        x = (uint8_t)(R(0x6A) & 0xF8u);
        y = 8u;
        TW(3u + 2u + 2u + 2u + 3u, 0x2006, R(0x5F));
        TW(3u + 2u, 0x2006, (uint8_t)(R(0x5E) & 0xF8u));
        do {
            TW(4u, 0x2007, R(0x0300u + x));
            ++x;
            cycles(m, 2u + 2u + 3u);
        } while (--y != 0u);
        TW(3u, 0x2000, R(0xFC));
        cycles(m, 6u);
        return;
    }
    (void)RD(0x2002);
    TW(4u + 3u + 2u + 2u, 0x2000, (uint8_t)((R(0xFC) & 0x78u) | 0x04u));
    y = (uint8_t)(0x1Eu - R(0x6C));
    x = (uint8_t)(R(0x5B) & 3u);
    TW(2u + 2u + 3u + 2u + 2u + 2u + 3u, 0x2006, R(0x5D));
    TW(3u, 0x2006, R(0x5C));
    do {
        TW(4u, 0x2007, R(0x07B0u + x));
        ++x;
        cycles(m, 2u + 2u + 3u);
    } while (--y != 0u);
    R(0x1D) = (uint8_t)(R(0x6C) >> 2);
    y = (uint8_t)(8u - R(0x1D));
    x = R(0x6A);
    cycles(m, 3u + 2u + 2u + 3u + 2u + 2u + 3u + 2u + 3u + 3u);
    do {
        TW(3u, 0x2006, R(0x5F));
        TW(3u + 4u, 0x2006, R(0x5E));
        TW(4u, 0x2007, R(0x0300u + x));
        x = (uint8_t)(x + 8u);
        R(0x5E) = (uint8_t)(R(0x5E) + 8u);
        cycles(m, 2u + 2u + 2u + 2u + 3u + 2u + 2u + 3u + 2u + 3u);
    } while (--y != 0u);
    TW(3u, 0x2000, R(0xFC));
    cycles(m, 6u);
}

/* ---- the frame --------------------------------------------------------------- */

/* $C711: the pads.  $40/$41 held (A $80 ... Right $01), $42/$43 new,
 * $44/$45 the last held inverted. */
static void joy(Mm6Machine *m)
{
    int x;
    for (x = 1; x >= 0; --x) {
        uint8_t pad = (uint8_t)(m->pads >> (8 * x)), v = R(0x40u + (unsigned)x);
        int i;
        R(0x44u + (unsigned)x) = (uint8_t)(v ^ 0xFFu);
        for (i = 0; i < 8; ++i) { v = (uint8_t)((v << 1) | ((pad >> i) & 1u)); }
        R(0x40u + (unsigned)x) = v;
        R(0x42u + (unsigned)x) = (uint8_t)(v & R(0x44u + (unsigned)x));
    }
    if (R(0x067D) != 0u) { mm6_fault(m, 0x3EC73Fu); }   /* the demo's pads */
}

static uint8_t audio_y(Mm6Machine *m, uint8_t y)
{
    unsigned i;
    for (i = 0u; i < m->nlags; ++i) {
        if (m->lags[i].kind == MM6_AUDIO_Y && m->lags[i].frame + 1u == m->frame) { return m->lags[i].y; }
    }
    return y;
}

/* $C000 with no thread at work ($F2 = 0). */
static void nmi_full(Mm6Machine *m)
{
    int x;
    m->line = LINE_NMI;
    m->dot = 1u;
    g_timed = 1;
    ++m->frame;
    cycles(m, 7u + 13u + 5u);
    TW(10u, 0x2000, R(0xFC) & 0x78u);
    TW(6u, 0x2001, 0u);
    TW(7u, 0xA000, R(0xFB));
    cycles(m, 6u + 6u + 513u);
    WR(0x4014, 2u);
    if (R(0x60) != 0u) {
        mm6_ppu_column(m);
    } else if (R(0x47) != 0u) {
        mm6_ppu_queue(m);
        mm6_ppu_column(m);
    } else if (R(0x46) != 0u) {
        palette_upload(m);
        mm6_ppu_queue(m);
        mm6_ppu_column(m);
    } else {
        chr_chunk(m);
    }
    /* $C049 */
    (void)RD(0x2002);
    R(0x06A7) = (uint8_t)(R(0xF7) + R(0x069D));
    TW(16u, 0x2005, R(0x06A7));
    R(0x06A8) = R(0x57);
    TW(16u, 0x2005, (uint8_t)(R(0xF9) + R(0x069C)));
    R(0x0676) = R(0x0677);
    TW(12u, 0xC000, R(0x0672));
    TW(4u, 0xC001, R(0x0672));
    TW(8u, 0xE000u + R(0xF4), R(0x0672));             /* $F4 = 1: $E001, the IRQ on */
    TW(9u, 0x2001, R(0xFD) & 0xF9u);
    TW(17u, 0x2000, (uint8_t)(((R(0xFA) & 1u) << 1) | R(0xFC) | R(0xF8)));
    g_timed = 0;
    ++R(0xF3);
    for (x = 3; x >= 0; --x) {
        if (R(0x21u + (unsigned)x) == 1u && --R(0x25u + (unsigned)x) == 0u) { R(0x21u + (unsigned)x) = 4u; }
    }
    R(0xF2) = 0x88u;
    joy(m);
    /* $C0A9 (Y = 0 from the pads' loop) */
    if (R(0xF4) == 0u || R(0x0672) >= 0x70u) { sound_frame(m, audio_y(m, 0u)); }
    mm6_random(m);
}

/* $C000 with a thread at work: rendering off ($FD = 0), $C0A9 only; on
 * ($C0C0), the IRQ set up again ($F4), the scroll and the control, no
 * uploads, no OAM, no frame count, no timers, no pads. */
static void nmi_lag(Mm6Machine *m)
{
    m->line = LINE_NMI;
    m->dot = 1u;
    g_timed = 1;
    ++m->frame;
    cycles(m, 7u + 13u + 3u + 2u + 3u + 3u);
    if (R(0xFD) != 0u) {
        cycles(m, 3u + 3u);
        if (R(0xF4) != 0u) {
            cycles(m, 2u + 4u);
            R(0x0676) = R(0x0677);
            TW(4u + 4u, 0xC000, R(0x0672));
            TW(4u, 0xC001, R(0x0672));
            TW(3u + 5u, 0xE000u + R(0xF4), R(0x0672));
            (void)RD(0x2002);
            R(0x06A7) = (uint8_t)(R(0xF7) + R(0x069D));
            TW(4u + 3u + 2u + 4u + 4u, 0x2005, R(0x06A7));
            R(0x06A8) = R(0x57);
            TW(3u + 4u + 3u + 2u + 4u, 0x2005, (uint8_t)(R(0xF9) + R(0x069C)));
        } else {
            cycles(m, 3u);
        }
        TW(3u + 2u + 2u + 3u + 3u, 0x2000, (uint8_t)(((R(0xFA) & 1u) << 1) | R(0xFC) | R(0xF8)));
        cycles(m, 3u);
    }
    g_timed = 0;
    if (R(0xF4) == 0u || R(0x0672) >= 0x70u) { sound_frame(m, audio_y(m, 0u)); }
    mm6_random(m);
}

/* ---- the IRQ ($C14C) --------------------------------------------------------- */

/* $C14C: acknowledged and on again ($E000/$E001), handler $0676 ($C104:
 * its address in $1D/$1E), then $0676 + 1.  The stages' splits: $0C
 * ($C2D7: the next at $30 lines, the scroll halved -- the far background)
 * and $0D ($C2F0: the scroll back, the IRQ off, and the frame's sound,
 * $C1D7, which the NMI left to it). */
/* R5: RAM as the ROM's IRQ read it this frame (a kNN/jNN place: the
 * thread that sets it not there yet), else as the frame ended. */
static uint8_t irq_read(const Mm6Machine *m, uint8_t kind, uint8_t v)
{
    unsigned i;
    for (i = 0u; i < m->nlags; ++i) {
        if (m->lags[i].kind == kind && m->lags[i].frame == m->frame) { v = m->lags[i].y; }
    }
    return v;
}

/* $C3D8's RAM (R5, Centaur's water; $F4 on): every second frame $069C by
 * $05DE (3-$3F), $0672 = $70 - it; the splashes ($72) at $0672 - 6. */
static void water_ram(Mm6Machine *m)
{
    if ((R(0xF3) & 1u) && !(R(0x23) & 0x80u)) {
        uint8_t v = (uint8_t)(R(0x069C) + R(0x05DE));
        R(0x069C) = v;
        if (v < 3u) {
            R(0x069C) = 3u;
            R(0x05DE) = 1u;
        } else if (v >= 0x40u) {
            R(0x05DE) = 0xFFu;
        }
        R(0x0672) = (uint8_t)(0x70u - R(0x069C));
    }
    if (!(R(0x23) & 0x80u) || !(R(0xF3) & 1u)) {
        unsigned i;
        R(0x0678) = (uint8_t)(R(0x0672) - 6u);
        for (i = 0x15u; i != 0u; --i) {
            if (R(0x03A0u + i) == 0x72u) {
                R(0x04CBu + i) = R(0x0678);
                R(0x03BD) |= 0x80u;
            }
        }
    }
    R(0x05F5) = 0u;
}

void mm6_water_probe(Mm6Machine *m)
{
    unsigned i;
    if (m->probe_frame != (m->frame | 0x80000000u)) {
        m->probe_frame = m->frame | 0x80000000u;
        m->probe_n = 0u;
    }
    if (m->water_frame != (m->frame | 0x80000000u)) {
        for (i = 0u; i < m->nlags; ++i) {
            if (m->lags[i].kind == MM6_IRQ_WATER && m->lags[i].frame == m->frame) {
                if (m->lags[i].y == m->probe_n) {
                    m->water_069c = R(0x069C);
                    m->water_frame = m->frame | 0x80000000u;
                    if (R(0xF4) == 0u) { R(0x069C) = 0u; } else { water_ram(m); }
                }
                break;
            }
        }
    }
    ++m->probe_n;
}

uint8_t mm6_flip_3bd(const Mm6Machine *m)
{
    return irq_read(m, MM6_IRQ_FLIP, m->ram[0x03BDu]);
}

uint8_t mm6_splash_y(const Mm6Machine *m, uint8_t slot)
{
    unsigned i;
    for (i = 0u; i < m->nlags; ++i) {
        if (m->lags[i].kind == MM6_IRQ_SPLASH && m->lags[i].frame == m->frame && (uint8_t)m->lags[i].place == slot) {
            return m->lags[i].y;
        }
    }
    return m->ram[0x04CBu + (slot & 0x7Fu)];
}

static void irq(Mm6Machine *m, int line)
{
    uint8_t h;
    uint16_t a;
    m->line = (int16_t)line;
    m->dot = 260u;
    g_timed = 1;
    cycles(m, 5u + 7u + 13u);
    TW(4u, 0xE000, 0u);
    TW(4u, 0xE001, 0u);
    h = R(0x0676);
    a = (uint16_t)(RD(0xC116u + 2u * h) | (RD(0xC117u + 2u * h) << 8));
    R(0x1D) = (uint8_t)a;
    R(0x1E) = (uint8_t)(a >> 8);
    cycles(m, 6u + 4u + 2u + 2u + 4u + 3u + 4u + 3u + 5u);
    switch (a) {
    case 0xC2D7: {
        uint8_t v, c;
        TW(2u + 4u, 0xC000, 0x30u);
        R(0x0678) = R(0x06A8);
        v = R(0x06A7);
        c = (uint8_t)(R(0x0678) & 1u);
        R(0x0678) = (uint8_t)(R(0x0678) >> 1);
        v = (uint8_t)((v >> 1) | (c << 7));
        TW(4u + 4u + 4u + 6u + 2u + 4u, 0x2005, v);
        TW(4u, 0x2005, v);
        cycles(m, 6u);
        break;
    }
    case 0xC23A:                                      /* the ground below the line fixed: $2006 = $2300, no scroll */
        TW(2u + 6u + 20u + 10u + 2u + 4u, 0x2006, 0x23u);
        TW(2u + 4u, 0x2006, 0x00u);
        TW(4u, 0x2005, 0u);
        TW(4u, 0x2005, 0u);
        TW(4u, 0xE000, 0u);
        cycles(m, 6u);
        break;
    case 0xC1FB:                                      /* R5, the weapon menu's slide: above, -$F7; the sound */
    case 0xC218: {                                    /* ... below: $F7, the IRQ off */
        uint8_t f7 = m->irq_f7_frame == (m->frame | 0x80000000u) ? m->irq_f7 : R(0xF7);
        if (a == 0xC218u) {
            TW(3u + 4u, 0x2005, f7);
            TW(4u, 0x2005, f7);
            TW(3u + 4u, 0x2000, R(0xFC));
            TW(4u, 0xE000, R(0xFC));
            cycles(m, 6u);
            break;
        }
        TW(2u + 4u, 0xC000, 0x68u);
        TW(2u + 2u + 3u + 4u, 0x2005, (uint8_t)(0u - f7));
        TW(4u, 0x2005, (uint8_t)(0u - f7));
        TW(3u + 2u + 3u + 4u, 0x2000, (uint8_t)((R(0xF8) ^ 1u) | R(0xFC)));
        g_timed = 0;
        {
            uint8_t d9 = R(0xD9);
            unsigned i;
            for (i = 0u; i < m->nlags; ++i) {
                if (m->lags[i].kind == MM6_IRQ_RING && m->lags[i].frame == m->frame) { R(0xD9) = m->lags[i].y; }
            }
            sound_frame(m, audio_y(m, R(0x33)));
            R(0xD9) = d9;
        }
        break;
    }
    case 0xC18C: {                                    /* R5, Blizzard's rising floor: $2006 = $28E0 at $0673 lines ($C163 X = 4) */
        uint8_t v = irq_read(m, MM6_IRQ_0673, R(0x0673));
        TW(2u + 6u + 19u + 6u + 4u + 4u, 0xC000, v);
        TW(2u + 4u, 0x2006, 0x28u);
        TW(2u + 4u, 0x2006, 0xE0u);
        R(0x0674) = (uint8_t)(0x8Du - v);
        cycles(m, 2u + 2u + 4u + 4u + 6u);
        break;
    }
    case 0xC337:                                      /* R5, Knight's press: $2006 = $2800, the next at $069C + 8 lines; */
        TW(4u + 2u + 2u + 4u, 0xC000, (uint8_t)(R(0x069C) + 8u));   /* $069C by $05DE.$05C7, $0672 = $B0 - it */
        TW(2u + 4u, 0x2006, 0x28u);
        TW(2u + 4u, 0x2006, 0x00u);
        if (R(0xF4) == 0u) {
            cycles(m, 3u + 3u + 6u);
            break;
        }
        {
            unsigned sum = (unsigned)R(0x05F5) + R(0x05C7);
            uint8_t v;
            R(0x05F5) = (uint8_t)sum;
            v = (uint8_t)(R(0x069C) + R(0x05DE) + (sum >> 8));
            R(0x069C) = v;
            if ((v & 0x80u) || v == 0u) {             /* $C365 */
                if (R(0x57) == 6u) {                  /* $C3AE: the press stopped */
                    R(0xF4) = 0u;
                    R(0x71) = 0u;
                    R(0x069C) = 0u;
                    cycles(m, 60u);
                    break;
                }
                R(0xDC) = 0x55u;
                R(0x05C7) = 0u;
                R(0x05DE) = 4u;
            } else if (v >= 0x40u) {
                --R(0x069C);
                R(0xDC) = 0x56u;
                R(0x05C7) = 0xD4u;
                R(0x05DE) = 0xFFu;
            }
            if (R(0x57) == 6u) {                      /* $C390 */
                R(0xDC) = 0x57u;
                R(0x05C7) = 0u;
                R(0x05DE) = 0xFCu;
            }
            R(0x0672) = (uint8_t)(0xB0u - R(0x069C));
            if (R(0xDC) != 0xFFu) {                   /* a thread's yield after it in the ROM's frame (a zNN place) */
                unsigned i;
                for (i = 0u; i < m->nlags; ++i) {
                    if (m->lags[i].kind == MM6_IRQ_DC && m->lags[i].frame == m->frame) {
                        sound_queue(m, R(0xDC), m->lags[i].y);
                        R(0xDC) = 0xFFu;
                        break;
                    }
                }
            }
            cycles(m, 70u);
        }
        break;
    case 0xC3D8: {                                    /* R5, Centaur's water: $2006 = $2800, the next at $069C + 8 */
        int early = m->water_frame == (m->frame | 0x80000000u);    /* lines; every second frame $069C by $05DE, */
        TW(4u + 2u + 2u + 4u, 0xC000, (uint8_t)((early ? m->water_069c : R(0x069C)) + 8u));   /* 3-$3F, $0672 = $70 - it; */
        TW(2u + 4u, 0x2006, 0x28u);                                  /* the splashes ($72) at $0672 - 6 (and slot */
        TW(2u + 4u, 0x2006, 0x00u);                                  /* 6's $03B7 | $80); its RAM done already in an xNN frame */
        if (early) {
            cycles(m, R(0xF4) == 0u ? 3u + 3u + 2u + 4u + 6u : 60u);
            break;
        }
        if (R(0xF4) == 0u) {
            R(0x069C) = 0u;
            cycles(m, 3u + 3u + 2u + 4u + 6u);
            break;
        }
        water_ram(m);
        cycles(m, 60u);
        break;
    }
    case 0xC1AB:                                      /* ... its bottom: $2006 = $20E0 at $0674 lines, $F7; the sound */
    case 0xC1DB:                                      /* ... the ground: $2006 = $2300 ($C163 X = 3), $F7, the IRQ off */
    case 0xC3B8:                                      /* (R5, Knight's press's bottom: $2006 = $22E0, as $C1DB) */
    case 0xC453:                                      /* (R5, Centaur's water's bottom: $2006 = $21E0, as $C3B8, then the sound) */
        if (a == 0xC1ABu) {
            TW(4u + 4u, 0xC000, R(0x0674));
            TW(40u + 2u + 4u, 0x2006, 0x20u);
            TW(2u + 4u, 0x2006, 0xE0u);
        } else {
            TW(2u + 6u + 14u + 6u + 10u + 2u + 4u, 0x2006, a == 0xC3B8u ? 0x22u : a == 0xC453u ? 0x21u : 0x23u);
            TW(2u + 4u, 0x2006, a == 0xC1DBu ? 0x00u : 0xE0u);
        }
        {
            uint8_t f7 = a == 0xC1ABu || a == 0xC453u ? irq_read(m, MM6_IRQ_F7, R(0xF7)) : R(0xF7);   /* (a kNN place; R5: the water's too) */
            TW(3u + 4u, 0x2005, f7);
            TW(4u, 0x2005, f7);
        }
        if (a == 0xC1DBu || a == 0xC3B8u) {
            TW(4u, 0xE000, R(0xF7));
            cycles(m, 6u);
            break;
        }
        if (a == 0xC453u) {
            TW(4u, 0xE000, R(0xF7));
            cycles(m, 3u);
        }
        cycles(m, 6u);
        g_timed = 0;
        {                                             /* JSR $C8C1: the frame's sound, as $C2F0's */
            uint8_t d9 = R(0xD9);
            unsigned i;
            for (i = 0u; i < m->nlags; ++i) {
                if (m->lags[i].kind == MM6_IRQ_RING && m->lags[i].frame == m->frame) { R(0xD9) = m->lags[i].y; }
            }
            sound_frame(m, audio_y(m, R(0x33)));
            R(0xD9) = d9;
        }
        break;
    case 0xC4A3:                                      /* the weapon's screen: the scroll 0 below, the IRQ off */
        (void)RD(0x2002);
        TW(4u + 2u + 4u, 0x2005, 0u);
        TW(4u, 0x2005, 0u);
        TW(4u, 0xE000, 0u);
        cycles(m, 6u);
        break;
    case 0xC48F:                                      /* the weapon's screen: the band's scroll ($0678), the sound */
    case 0xC2F0:
        if (a == 0xC48Fu) {
            TW(2u + 4u, 0xC000, 0x6Eu);
            (void)RD(0x2002);
            TW(4u + 4u + 4u, 0x2005, R(0x0678));
            TW(4u, 0x2005, R(0x0678));
            cycles(m, 3u + 6u);
        } else {
            TW(4u + 4u, 0x2005, R(0x06A7));
            TW(4u, 0x2005, R(0x06A7));
            TW(4u, 0xE000, R(0x06A7));
            cycles(m, 3u + 6u);
        }
        g_timed = 0;
        {                                             /* the ring as the ROM's IRQ found it (a qNN place) */
            uint8_t d9 = R(0xD9);
            unsigned i;
            for (i = 0u; i < m->nlags; ++i) {
                if (m->lags[i].kind == MM6_IRQ_RING && m->lags[i].frame == m->frame) { R(0xD9) = m->lags[i].y; }
            }
            sound_frame(m, audio_y(m, R(0x33)));      /* Y: the interrupted thread's */
            R(0xD9) = d9;
        }
        break;
    case 0xC2FF:                                      /* R5 (Tomahawk Man's, $0677 = $0E): the next a line on, */
        TW(2u + 4u, 0xC000, 1u);                      /* no scroll; $14 lines of the shake from $F3 bit 2 */
        TW(2u + 4u, 0x2005, 0u);
        TW(4u, 0x2005, 0u);
        R(0x0678) = 0x14u;
        R(0x0679) = (uint8_t)((R(0xF3) & 4u) >> 2);
        cycles(m, 2u + 4u + 3u + 2u + 2u + 2u + 4u + 6u);
        break;
    case 0xC31B: {                                    /* ... each two lines on: the scroll $0679 both ways, */
        uint8_t v = R(0x0679);                        /* flipped; again ($0676 back) till $0678 runs out */
        TW(2u + 4u, 0xC000, 2u);
        TW(4u + 4u, 0x2005, v);
        TW(4u, 0x2005, v);
        R(0x0679) = (uint8_t)(v ^ 1u);
        if (--R(0x0678) == 0u) {
            cycles(m, 2u + 4u + 6u + 3u + 6u);
        } else {
            --R(0x0676);
            cycles(m, 2u + 4u + 6u + 2u + 6u + 6u);
        }
        break;
    }
    case 0xC475:                                      /* R6, Mr. X 4's machine (split $16): the next in $0B */
        TW(2u + 4u, 0xC000, 0x0Bu);                   /* lines, $2006 = $2000 ($C163 X = 2), then the */
        TW(2u + 6u + 15u + 2u + 4u, 0x2006, 0x20u);   /* chain on at $12 + 1 ($C3B8, the bottom) */
        TW(2u + 4u, 0x2006, 0x00u);
        R(0x0676) = 0x12u;
        cycles(m, 2u + 4u + 6u);
        break;
    case 0xC4B2:                                      /* R6, the Wily Machine's (split $19): $2006 = $2300 */
    case 0xC4F2: {                                    /* ($C163 X = 3), $0678 both ways; every other frame */
        uint8_t v = R(0x0678);                        /* $0678 += $0679 (and $069B = -$0679 while $05B1 */
        unsigned c0;                                  /* is 0); $C4F2 (split $1A, the Capsule's): only while */
        TW(2u + 6u + 14u + 6u + 10u + 2u + 4u, 0x2006, 0x23u);   /* slot 8 is, every fourth */
        TW(2u + 4u, 0x2006, 0x00u);
        TW(4u + 4u, 0x2005, v);
        TW(4u, 0x2005, v);
        if (a == 0xC4B2u) {
            v = (uint8_t)(R(0xF3) >> 1);
            if (!(R(0xF3) & 1u)) {
                TW(3u + 2u + 3u + 4u, 0xE000, v);
                cycles(m, 6u);
                break;
            }
            c0 = 3u + 2u + 2u;
        } else {
            if (R(0x03A8) == 0u) {
                cycles(m, 4u + 3u + 6u);
                break;
            }
            v = (uint8_t)(R(0xF3) & 3u);
            if (v != 0u) {
                TW(4u + 2u + 3u + 2u + 2u + 4u, 0xE000, v);
                cycles(m, 6u);
                break;
            }
            c0 = 4u + 2u + 3u + 2u + 3u;
        }
        R(0x0678) = (uint8_t)(R(0x0678) + R(0x0679));   /* $C4D4 */
        v = R(0x05B1);
        if (v != 0u) {
            TW(c0 + 4u + 2u + 4u + 4u + 4u + 3u + 4u, 0xE000, v);
        } else {
            v = (uint8_t)(R(0x0679) ^ 0xFFu);
            R(0x069B) = (uint8_t)(v + 1u);
            TW(c0 + 4u + 2u + 4u + 4u + 4u + 2u + 4u + 2u + 4u + 6u + 4u, 0xE000, v);
        }
        cycles(m, 6u);
        break;
    }
    default:
        mm6_fault(m, 0x3E0000u | a);                  /* a split not lifted */
        break;
    }
    ++R(0x0676);
    g_timed = 0;
}

static void finish_frame(Mm6Machine *m)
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
        if ((ctrl & 0x18u) == 0x10u) { clk = 1; }
        if (clk && (mask & 0x18u) != 0u && mm3_mmc3_clock(&c)) {
            irq(m, line);                             /* its writes come after: the loop meets them */
        }
    }
    while (i < m->nwrites) {
        const Mm3VideoWrite *w = &m->writes[i++];
        if (w->addr >= 0xC000u) { mm3_mmc3_write(&c, w->addr, w->val); }
    }
    m->regs.mapper.irq_counter = c.irq_counter;
    m->regs.mapper.irq_reload = c.irq_reload;
}

void mm6_machine_render(const Mm6Machine *m, uint8_t *out_rgba)
{
    static Mm3VideoLine lines[240];
    Mm3VideoRegs r = m->frame_regs;
    mm3_video_frame(&r, m->writes, m->nwrites, lines);
    mm3_video_render_ex(m->ciram, m->palette, &m->rom, lines, m->oam, m->spill.shown, m->spill.shown_n,
                        mm3_video_nolimit, out_rgba);
}

static void end_frame(Mm6Machine *m, int lag)
{
    uint16_t pads;
    finish_frame(m);
    pads = m->io.frame != NULL ? m->io.frame(m->io.user, m) : 0u;
    if (!lag) { m->pads = pads; }
    m->frame_regs = m->regs;
    m->nwrites = 0u;
    if (lag) { nmi_lag(m); } else { nmi_full(m); }
    if (m->line < LINE_THREAD) {
        m->line = LINE_THREAD;
        m->dot = 0u;
    }
}

static int lag_due(Mm6Machine *m, char place, uint8_t slot)
{
    while (m->lag_i < m->nlags && (m->lags[m->lag_i].kind != MM6_LAG || m->lags[m->lag_i].frame < m->frame)) { ++m->lag_i; }
    return m->lag_i < m->nlags && m->lags[m->lag_i].frame == m->frame &&
           m->lags[m->lag_i].place == place && (place == 0 || m->lags[m->lag_i].y == slot);
}

void mm6_lag(Mm6Machine *m)
{
    if (!lag_due(m, 0, 0u)) { return; }
    ++m->lag_i;
    end_frame(m, 1);
}

void mm6_lag_at(Mm6Machine *m, char place, uint8_t slot)
{
    if (!lag_due(m, place, slot)) { return; }
    ++m->lag_i;
    end_frame(m, 1);
}

/* ---- threads ----------------------------------------------------------------- */

void mm6_thread_create(Mm6Machine *m, uint8_t x)
{
    uint8_t y = RD(0xC632u + x);
    R(0x21u + y) = 8u;
    R(0x29u + y) = RD(0xC668u + x);
    R(0x2Du + y) = RD(0xC64Du + x);
    R(0x34u + y) = RD(0xC683u + x);
    R(0x38u + y) = R(0x34u + y);
    m->tpc[y] = (uint16_t)(R(0x29u + y) | (R(0x2Du + y) << 8));
}

void mm6_thread_kill(Mm6Machine *m, uint8_t y)
{
    R(0x21u + y) = 0u;
}

/* $C5F6/$C5F9 for the running thread: its state kept ($3C/$34/$38/$25,
 * $21 = 1, $29 = the stack after the three pushes), and a sound in $DC
 * queued. */
void mm6_yield(Mm6Machine *m, uint8_t frames)
{
    uint8_t y = R(0x33), s = (uint8_t)(m->sp - 3u);   /* inside the routine, after PHA x3 */
    R(0x31) = frames;
    R(0x3Cu + y) = R(0x10);
    R(0x34u + y) = R(0x4A);
    R(0x38u + y) = R(0x4B);
    R(0x25u + y) = R(0x31);
    R(0x21u + y) = 1u;
    R(0x29u + y) = s;
    if (y == 0u) { mm6_lag_at(m, 'w', 0u); }         /* a lag in thread 0's yield, before its sound */
    if (R(0xDC) != 0xFFu) {
        sound_queue(m, R(0xDC), s);
        R(0xDC) = 0xFFu;
    }
    if (y == 0u) { mm6_lag_at(m, 'w', 1u); }         /* ... after it */
}

/* $C588: thread y to run ($33, its banks, $21 = 2); resumed ($10 and the
 * stack back) or started (the stack at $C5C3,y; $31/$32 = its start). */
static uint8_t thread_enter(Mm6Machine *m, uint8_t y)
{
    uint8_t st = R(0x21u + y);
    R(0x33) = y;
    m->sp = 0xFFu;
    mm6_bank_push(m, R(0x34u + y), 0xFFu);
    mm6_bank_r7(m, R(0x38u + y));
    R(0x21u + y) = 2u;
    if (st == 8u) {
        m->sp = RD(0xC5C3u + y);
        R(0x31) = R(0x29u + y);
        R(0x32) = R(0x2Du + y);
    } else {
        R(0x10) = R(0x3Cu + y);
        m->sp = (uint8_t)(R(0x29u + y) + 3u);
    }
    return st;
}

/* $C568: the scheduler, until thread 0 runs again. */
static void schedule(Mm6Machine *m)
{
    for (;;) {
        int y;
        uint8_t st;
        R(0x33) = 0xFFu;
        mm6_lag_at(m, 's', 0u);                       /* the NMI in the scan ($C568-$C57B): a lag */
        for (;;) {
            for (y = 0; y < 4; ++y) {
                uint8_t st = R(0x21u + (unsigned)y);
                if (!(st & 0x80u) && st >= 4u) { break; }
            }
            if (y < 4) { break; }
            R(0xF2) = 0u;
            end_frame(m, 0);
            if (m->faults > 64u) { return; }
        }
        st = thread_enter(m, (uint8_t)y);
        if (y == 0) { return; }
        if (st != 8u) { m->sp = (uint8_t)(m->sp + 2u); }   /* the RTS out of $C5F6 */
        mm6_lag_at(m, 't', (uint8_t)y);               /* a lag with rendering on in thread y's pass */
        if (y == 3) { mm6_thread3_step(m); } else { mm6_thread_step(m, (uint8_t)y); }
    }
}

void mm6_wait(Mm6Machine *m, uint8_t frames)
{
    /* the caller's JSR is done (MM6_JSR): sp is inside the routine */
    if (R(0x33) != 0u) { mm6_fault(m, 0x3EC5F6u); return; }   /* only thread 0 waits in C */
    mm6_yield(m, frames);
    schedule(m);                                      /* back with sp inside the routine */
}

void mm6_wait1(Mm6Machine *m)
{
    mm6_wait(m, 1u);
}

/* ---- PPU helpers ------------------------------------------------------------- */

/* $C9BF: the nametables $2000-$2BFF cleared, rendering off meanwhile ($FD
 * kept: the NMI turns it back on). */
void mm6_nt_clear(Mm6Machine *m)
{
    uint8_t fd = R(0xFD);
    unsigned x, y;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA $FD */
    R(0xFD) = 0u;
    WR(0x2001, 0u);
    WR(0x2000, R(0xFC) & 0xFBu);
    (void)RD(0x2002);
    WR(0x2006, 0x20u);
    WR(0x2006, 0x00u);
    for (x = 0u; x < 12u; ++x) {
        for (y = 0u; y < 256u; ++y) { WR(0x2007, 0u); }
        mm6_lag(m);
    }
    R(0xFD) = fd;
    m->sp = (uint8_t)(m->sp + 1u);
}

/* $C9EF: palette set A ($9000/$9100 of bank $37, or $28 when $06A0): its
 * first byte the offset into $0360, then colours ($40 set: a $0F before
 * it; $80 set: the last); X/Y kept ($01/$02). */
void mm6_palette(Mm6Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t v = 0u, bank;
    unsigned p;
    R(0x01) = x;
    R(0x02) = y;
    bank = R(0x06A0) != 0u ? 0x28u : 0x37u;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    mm6_bank_push(m, bank, a);
    R(0x08) = RD(0x9000u + a);
    R(0x09) = RD(0x9100u + a);
    p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
    x = RD(p);
    y = 1u;
    do {
        v = RD(p + y);
        if (v & 0x40u) {
            R(0x00) = v;
            R(0x0360u + x) = 0x0Fu;
            ++x;
            v = R(0x00);
        }
        if (v & 0x80u) { y = 0xFFu; }
        v &= 0x3Fu;
        R(0x0360u + x) = v;
        ++x;
    } while (++y != 0u);
    ++R(0x46);
    (void)mm6_bank_pop(m, v, x);
    m->sp = (uint8_t)(m->sp + 1u);
}

/* $CA3D: faded out ($48 up to $50, 4 frames a step), rendering off. */
void mm6_fade_out(Mm6Machine *m)
{
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    do {
        ++R(0x46);
        MM6_JSR(m, mm6_wait(m, 4u));
        R(0x48) = (uint8_t)(R(0x48) + 0x10u);
    } while (R(0x48) < 0x50u);
    R(0xFD) = 0u;
    WR(0x2001, 0u);
    m->sp = (uint8_t)(m->sp + 1u);
}

/* $CA89: rendering on ($FD = $1E), faded in ($48 down to 0). */
void mm6_fade_in(Mm6Machine *m)
{
    m->sp = (uint8_t)(m->sp - 1u);
    R(0xFD) = 0x1Eu;
    do {
        ++R(0x46);
        MM6_JSR(m, mm6_wait(m, 4u));
        R(0x48) = (uint8_t)(R(0x48) - 0x10u);
    } while (!(R(0x48) & 0x80u));
    R(0x48) = 0u;
    m->sp = (uint8_t)(m->sp + 1u);
}

void mm6_fade_sub(Mm6Machine *m, uint8_t x)
{
    int y;
    for (y = 3; y >= 0; --y, --x) {
        uint8_t a = (uint8_t)(R(0x0360u + x) - 0x10u);
        R(0x0360u + x) = (a & 0x80u) ? 0x0Fu : a;
    }
    R(0x46) = 1u;
}

void mm6_fade_from(Mm6Machine *m, uint8_t x)
{
    int y;
    for (y = 3; y >= 0; --y, --x) {
        uint8_t a = (uint8_t)(R(0x0380u + x) - R(0x49));
        R(0x0360u + x) = (a & 0x80u) ? 0x0Fu : a;
    }
    R(0x46) = 1u;
}

void mm6_palette_keep(Mm6Machine *m)
{
    int x;
    for (x = 0x1F; x >= 0; --x) { R(0x0380u + (unsigned)x) = R(0x0360u + (unsigned)x); }
}

/* $C95C: CHR set A's entry (bank $37 $8000 + 4A): $87 tiles, to $85/$86,
 * from $83/$84 ($8000 +) of bank $8A. */
static void chr_entry(Mm6Machine *m, uint8_t a, uint8_t x)
{
    unsigned p;
    uint8_t b, c;
    R(0x82) = 0u;
    c = (uint8_t)(a >> 7);
    a = (uint8_t)(a << 1);
    R(0x82) = (uint8_t)((R(0x82) << 1) | c);
    c = (uint8_t)(a >> 7);
    a = (uint8_t)(a << 1);
    R(0x82) = (uint8_t)((R(0x82) << 1) | c);
    R(0x81) = a;
    R(0x82) = (uint8_t)(R(0x82) + 0x80u);
    mm6_bank_push(m, 0x37u, x);
    p = (unsigned)R(0x81) | ((unsigned)R(0x82) << 8);
    R(0x87) = RD(p);
    R(0x86) = 0u;
    b = RD(p + 1u);
    R(0x86) = (uint8_t)(b >> 4);
    R(0x85) = (uint8_t)(b << 4);
    R(0x83) = RD(p + 2u);
    b = RD(p + 3u);
    c = (uint8_t)(((b & 1u) << 4) | (R(0x83) >> 4));
    R(0x83) = (uint8_t)(R(0x83) << 4);
    R(0x84) = (uint8_t)(c | 0x80u);
    R(0x86) = (uint8_t)(((b & 0x80u) >> 3) | R(0x86));
    R(0x8A) = (uint8_t)((b & 0x7Eu) >> 1);
    (void)mm6_bank_pop(m, R(0x8A), x);
}

/* $CAA4: CHR set A.  Rendering on: into thread 3's ring ($07F0, $07F8
 * read, $07F9 write; a frame waited while it is full).  Off: straight to
 * the PPU (thread 3 idle first). */
void mm6_chr(Mm6Machine *m, uint8_t a, uint8_t x)
{
    R(0x00) = x;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    if (R(0xFD) != 0u) {
        uint8_t n;
        for (;;) {
            n = (uint8_t)((R(0x07F9) + 1u) & 7u);
            if (n != R(0x07F8)) { break; }
            MM6_JSR(m, mm6_wait1(m));
        }
        x = R(0x07F9);
        R(0x07F9) = n;
        R(0x07F0u + x) = a;
    } else {
        unsigned src;
        uint8_t v = 0u;
        while (R(0x84) != 0u) { MM6_JSR(m, mm6_wait1(m)); }
        MM6_JSR(m, chr_entry(m, a, 0u));
        R(0xFD) = 0u;
        WR(0x2001, 0u);
        WR(0x2000, R(0xFC) & 0xFBu);
        mm6_bank_push(m, R(0x8A), 0u);
        (void)RD(0x2002);
        WR(0x2006, R(0x86));
        WR(0x2006, R(0x85));
        do {
            unsigned y;
            src = (unsigned)R(0x83) | ((unsigned)R(0x84) << 8);
            for (y = 0u; y < 0x10u; ++y) { WR(0x2007, RD(src + y)); }
            v = (uint8_t)(R(0x83) + 0x10u);
            R(0x83) = v;
            v = (uint8_t)(R(0x84) + (v < 0x10u));
            R(0x84) = v;
            --R(0x87);
            mm6_lag(m);
        } while (R(0x87) != 0u);
        (void)mm6_bank_pop(m, v, 0u);
        R(0x84) = 0u;
        WR(0x2000, R(0xFC));
    }
    m->sp = (uint8_t)(m->sp + 1u);
}

/* $CAAA: CHR set A into thread 3's ring, whatever $FD. */
void mm6_chr_queue(Mm6Machine *m, uint8_t a)
{
    uint8_t n, x;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    for (;;) {
        n = (uint8_t)((R(0x07F9) + 1u) & 7u);
        if (n != R(0x07F8)) { break; }
        MM6_JSR(m, mm6_wait1(m));
    }
    x = R(0x07F9);
    R(0x07F9) = n;
    R(0x07F0u + x) = a;
    m->sp = (uint8_t)(m->sp + 1u);
}

void mm6_sound_queue(Mm6Machine *m, uint8_t id, uint8_t x)
{
    sound_queue(m, id, x);
}

/* ---- thread 3 ($C905): the CHR ring, a set at a time through the NMI --------- */

void mm6_thread3_step(Mm6Machine *m)
{
    uint16_t pc = m->tpc[3];
    for (;;) {
        switch (pc) {
        case 0xC905:                                  /* JSR $C62B */
            MM6_JSR(m, mm6_yield(m, 1u));
            m->tpc[3] = 0xC908u;
            return;
        case 0xC908: {
            uint8_t a = (uint8_t)(R(0x07F8) & 7u);
            R(0x07F8) = a;
            if (a == R(0x07F9)) { pc = 0xC905u; continue; }
            MM6_JSR(m, chr_entry(m, R(0x07F0u + a), a));
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $C92D */
            R(0x89) = 0u;
            pc = 0xC931u;
            continue;
        }
        case 0xC931:                                  /* JSR $C62B inside $C92D */
            MM6_JSR(m, mm6_yield(m, 1u));
            m->tpc[3] = 0xC934u;
            return;
        case 0xC934: {
            uint8_t v;
            if (R(0x89) == 0u) { pc = 0xC931u; continue; }
            v = (uint8_t)(R(0x89) + R(0x85));
            R(0x86) = (uint8_t)(R(0x86) + (v < R(0x85)));
            R(0x85) = v;
            v = (uint8_t)(R(0x89) + R(0x83));
            R(0x84) = (uint8_t)(R(0x84) + (v < R(0x83)));
            R(0x83) = v;
            R(0x87) = (uint8_t)(R(0x87) - R(0x88));
            if (R(0x87) != 0u) {
                R(0x89) = 0u;
                pc = 0xC931u;
                continue;
            }
            R(0x84) = 0u;
            m->sp = (uint8_t)(m->sp + 2u);            /* RTS from $C92D */
            R(0x07F0u + R(0x07F8)) = 0u;
            ++R(0x07F8);
            pc = 0xC908u;
            continue;
        }
        default:
            mm6_fault(m, 0x3E0000u | pc);
            R(0x21 + 3) = 0u;
            return;
        }
    }
}

/* ---- reset ($FF70, $C51E) ---------------------------------------------------- */

void mm6_machine_reset(Mm6Machine *m, const Mm3Rom *rom, const Mm6Io *io)
{
    unsigned i;
    int y;
    memset(m, 0, sizeof *m);
    m->spawn_only = -1;
    m->rom = *rom;
    m->rom.chr = m->chr;
    /* CHR-RAM's power-on contents are undefined; fceux fills it 00 x 4,
     * FF x 4, and the parity runs hold the port to fceux. */
    for (i = 0u; i < sizeof m->chr; ++i) { m->chr[i] = (uint8_t)((i & 4u) ? 0xFFu : 0x00u); }
    m->io = *io;
    mm3_mmc3_init_rom(&m->regs.mapper, &m->rom);
    m->audio.ram = m->ram;
    m->audio.prg = rom->prg;
    mm3_audio_layout(&m->audio, 6);
    m->line = LINE_THREAD;
    WR(0x2000, 0u);
    WR(0x2001, 0u);
    WR(0xE000, 0u);
    (void)RD(0x2002);
    for (i = 0u; i < 16u; ++i) {                       /* $2006 pairs of $10 and $00 */
        uint8_t a = (i & 1u) ? 0x00u : 0x10u;
        WR(0x2006, a);
        WR(0x2006, a);
    }
    memset(m->ram, 0, sizeof m->ram);
    R(0xFB) = 1u;
    WR(0xA000, 1u);
    for (y = 5; y >= 0; --y) {
        WR(0x8000, (uint8_t)y);
        WR(0x8001, RD(0xFF50u + (unsigned)y));        /* the CHR banks */
    }
    /* $C51E (the cartridge check passes: $FFE0-$FFEF as $C53E) */
    R(0xDC) = 0xFFu;
    R(0xFC) = 0x88u;
    WR(0x2000, 0x88u);
    R(0xFD) = 0x18u;
    mm6_thread_create(m, 0u);
    mm6_thread_create(m, 1u);
    /* $C568: thread 0 starts at once */
    R(0x33) = 0xFFu;
    thread_enter(m, 0u);
}
