/* mm3_machine.c -- the machine the lifted Mega Man 3 runs on.  See
 * mm3_machine.h; the routines are MM3's (third_party/mm3_lsmmega/home/),
 * transcribed. */
#include "core/mm3_machine.h"

#include <string.h>

#include "core/mm3_objects.h"
#include "core/mm3_ram.h"

/* Home-bank addresses (mm3.dbg). */
#define IRQ_LO_POINTERS      0xC4C8u
#define IRQ_HI_POINTERS      0xC4DAu
#define IRQ_3_SPLITS_2_LO    0xC4D0u
#define IRQ_3_SPLITS_2_HI    0xC4E2u
#define H_IRQ_3_SPLITS_1     0xC297u
#define H_IRQ_3_SPLITS_2     0xC2D2u
#define H_IRQ_DONE           0xC4BAu
#define H_IRQ_WEAPONS_MENU   0xC152u
#define H_IRQ_GEMINI         0xC198u

#define LINE_NMI      (-21)           /* the NMI: taken on line 241 */
#define LINE_THREAD   (-2)            /* the game thread's: see mm3_machine.h */

/* ---- the bus ---------------------------------------------------------------- */

static int g_timed;                   /* in the NMI or an IRQ handler: see cycles() */

static void log_write(Mm3Machine *m, uint16_t addr, uint8_t v)
{
    if (m->nwrites < MM3_MAX_VIDEO_WRITES) {
        Mm3VideoWrite *w = &m->writes[m->nwrites++];
        w->line = m->line;
        w->dot = m->dot;
        w->addr = addr;
        w->val = v;
        w->thread = (uint8_t)!g_timed;
    } else {
        (void)MM3_FAULT(m);
    }
}

static unsigned ciram_index(const Mm3Mmc3 *mp, unsigned a)
{
    unsigned table = (a >> 10) & 3u;
    unsigned phys = mp->mirroring ? (table >> 1) : (table & 1u);
    return phys * 0x400u + (a & 0x3FFu);
}

static void vram_write(Mm3Machine *m, uint8_t v)
{
    unsigned a = m->regs.v & 0x3FFFu;
    if (a >= 0x3F00u) {
        unsigned i = a & 0x1Fu;
        if ((i & 0x13u) == 0x10u) { i &= 0x0Fu; }
        m->palette[i] = v;
    } else if (a >= 0x2000u) {
        m->ciram[ciram_index(&m->regs.mapper, a)] = v;
    }
    m->regs.v = (uint16_t)((m->regs.v + ((m->regs.ctrl & 0x04u) ? 32u : 1u)) & 0x7FFFu);
}

uint8_t mm3_rd(Mm3Machine *m, uint16_t addr)
{
    if (addr < 0x2000u) { return m->ram[addr & 0x7FFu]; }
    if (addr >= 0x8000u) { return mm3_mmc3_read(&m->regs.mapper, &m->rom, addr); }
    if ((addr & 0xE007u) == 0x2002u) {
        m->regs.w = 0u;
        return 0x80u;
    }
    return 0u;
}

void mm3_wr(Mm3Machine *m, uint16_t addr, uint8_t v)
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

#define RD(a)     mm3_rd(m, (uint16_t)(a))
#define WR(a, v)  mm3_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]

/* The CPU's time within the frame, 3 dots a cycle -- counted in the NMI
 * and the IRQ handlers (whose timing is fixed code), where it places their
 * writes; the game thread's writes are not timed (see mm3_machine.h). */
static void cycles(Mm3Machine *m, unsigned c)
{
    unsigned d;
    if (!g_timed) { return; }
    d = m->dot + 3u * c;
    while (d >= 341u) { d -= 341u; ++m->line; }
    m->dot = (uint16_t)d;
}

/* A write at the end of an instruction `c` cycles on from the last. */
#define TW(c, a, v) do { cycles(m, (c)); WR((a), (v)); } while (0)

/* ---- home-bank routines ------------------------------------------------------ */

/* _music_queue / _sfx_queue keep the caller's X in $00 and the id in $01. */
void mm3_music_queue(Mm3Machine *m, uint8_t id, uint8_t x)
{
    R(z00) = x;
    R(z01) = id;
    mm3_audio_music_queue(&m->audio, id);
}

int mm3_sfx_queue(Mm3Machine *m, uint8_t id, uint8_t x)
{
    int carry = R(zsfx_queue + R(zsfx_queue_index)) >= 0x88u;   /* the CMP #$88's carry */
    R(z00) = x;
    R(z01) = id;
    mm3_audio_sfx_queue(&m->audio, id);
    return carry;
}

void mm3_bankswitch(Mm3Machine *m)
{
    ++R(zbankswitching);
    R(zbank_select) = 6u;
    WR(0x8000, 6u);
    R(zbank_data_1) = R(zbank_data_1_undo);
    WR(0x8001, R(zbank_data_1_undo));
    R(zbank_select) = 7u;
    WR(0x8000, 7u);
    R(zbank_data_2) = R(zbank_data_2_undo);
    WR(0x8001, R(zbank_data_2_undo));
    --R(zbankswitching);
    if (R(zaudio_bankswitching) != 0u) { (void)MM3_FAULT(m); }   /* the NMI never lands inside here */
}

void mm3_chr_bankswitch(Mm3Machine *m)
{
    unsigned x;
    R(zchr_bank_select_index) = 0u;
    for (x = 0u; x < 6u; ++x) {
        WR(0x8000, x);
        WR(0x8001, R(zchr_bank_data + x));
    }
}

void mm3_chr_bankswitch_update(Mm3Machine *m) { R(zchr_bank_select_index) = 0xFFu; }

/* LC752 / LC74C: the palette ($0620) faded out or in, 4 frames a step. */
static void fade(Mm3Machine *m, uint8_t start, uint8_t step)
{
    R(0x0Fu) = start;
    R(0x0Du) = step;
    R(0x0Eu) = 4u;
    for (;;) {
        int y;
        uint8_t n;
        for (y = 0x1F; y >= 0; --y) { R(acurrent_background_palette + (unsigned)y) = R(0x0620u + (unsigned)y); }
        for (y = 0x1F; y >= 0; --y) {
            uint8_t v = (uint8_t)(R(acurrent_background_palette + (unsigned)y) - R(0x0Fu));
            R(acurrent_background_palette + (unsigned)y) = (v & 0x80u) ? 0x0Fu : v;
        }
        R(zpalette_update_flag) = 0xFFu;
        for (n = R(0x0Eu); n != 0u; --n) { mm3_thread_wait(m); }
        R(0x0Fu) = (uint8_t)(R(0x0Fu) + R(0x0Du));
        if (R(0x0Fu) == 0x50u || (R(0x0Fu) & 0x80u)) { return; }
    }
}

void mm3_fade_out(Mm3Machine *m) { fade(m, 0x10u, 0x10u); }
void mm3_fade_in(Mm3Machine *m)  { fade(m, 0x30u, 0xF0u); }

void mm3_disable_nmi(Mm3Machine *m)
{
    R(zppu_ctrl) &= 0x13u;                 /* background_table_right | nametable_top_right */
    WR(0x2000, R(zppu_ctrl));
}

void mm3_enable_nmi(Mm3Machine *m)
{
    R(zppu_ctrl) |= 0x80u;
    WR(0x2000, R(zppu_ctrl));
}

void mm3_disable_render(Mm3Machine *m)
{
    ++R(zrender_flag);
    R(zppu_mask) = 0u;
    WR(0x2001, 0u);
}

void mm3_enable_render(Mm3Machine *m)
{
    --R(zrender_flag);
    R(zppu_mask) = 0x18u;
    WR(0x2001, 0x18u);
}

void mm3_init_ppu(Mm3Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    unsigned n, i;
    R(z00) = a;
    R(z01) = x;
    R(z02) = y;
    (void)RD(0x2002);
    WR(0x2000, R(zppu_ctrl) & 0xFEu);
    WR(0x2006, a);
    WR(0x2006, 0u);
    n = (a >= 0x20u) ? 4u : y;             /* a nametable: 4 x 256; else Y pages */
    if (n == 0u) { n = 256u; }
    for (i = 0u; i < n * 256u; ++i) { WR(0x2007, x); }
    if (a >= 0x20u) {
        WR(0x2006, (uint8_t)(a + 3u));     /* ADC #$02 with the CMP's carry set */
        WR(0x2006, 0xC0u);
        for (i = 0u; i < 0x40u; ++i) { WR(0x2007, y); }
    }
    /* The game thread's writes are not timed, but this one takes ~80 lines
     * (9 cycles a byte): the thread's later writes this frame come that much
     * later -- the render-on after it most of all, the MMC3's counter not
     * clocking meanwhile (the ending: the frame's IRQ never comes). */
    if (!g_timed && m->line >= LINE_THREAD) {
        unsigned cyc = n * 256u * 9u + (a >= 0x20u ? 0x40u * 9u : 0u) + 40u;
        unsigned d = (unsigned)m->dot + 3u * cyc;
        m->line = (int16_t)(m->line + (int16_t)(d / 341u));
        m->dot = (uint16_t)(d % 341u);
    }
}

static void screen_update(Mm3Machine *m, uint8_t x)
{
    for (;;) {
        uint8_t a = R(ascreen_ppu_address + x), y;
        if (a & 0x80u) { cycles(m, 4u + 3u + 6u); return; }   /* LDA / BMI taken / RTS */
        TW(4u + 2u + 4u, 0x2006, a);
        TW(4u + 4u, 0x2006, R(ascreen_ppu_address + 1u + x));
        y = R(ascreen_ppu_size + x);
        cycles(m, 4u);
        for (;;) {
            TW(4u + 4u, 0x2007, R(ascreen_ppu_data + x));
            ++x;
            if ((int8_t)--y < 0) { cycles(m, 2u + 2u + 2u); break; }
            cycles(m, 2u + 2u + 3u);
        }
        x = (uint8_t)(x + 3u);
        if (x == 0u) { cycles(m, 6u + 2u + 6u); return; }
        cycles(m, 6u + 4u);                           /* BNE back crosses into page $C4 */
    }
}

void mm3_screen_update_init(Mm3Machine *m)
{
    cycles(m, 6u + 2u + 3u);                           /* JSR / LDX / STX */
    R(zscreen_update_flag) = 0u;
    screen_update(m, 0u);
}

/* _joy: the pads read serially (bit 0 of each read = A first), then the
 * newly pressed buttons and the held ones, opposing directions cancelled. */
static void joy(Mm3Machine *m)
{
    uint8_t p1 = 0u, p2 = 0u;
    int i, x;
    for (i = 0; i < 8; ++i) {
        p1 = (uint8_t)((p1 << 1) | ((m->pads >> i) & 1u));
        p2 = (uint8_t)((p2 << 1) | ((m->pads >> (8 + i)) & 1u));
    }
    R(z00) = 0u;
    R(z01) = 0u;
    R(zjoy1_pressed_bits) = p1;
    R(zjoy2_pressed_bits) = p2;
    for (x = 1; x >= 0; --x) {
        uint8_t now = R(zjoy1_pressed_bits + x);
        R(zjoy1_pressed_bits + x) = (uint8_t)((now ^ R(zjoy1_pressed + x)) & now);
        R(zjoy1_pressed + x) = now;
    }
    for (x = 3; x >= 0; --x) {
        uint8_t b = R(zjoy1_pressed_bits + x);
        if ((b & 0x0Cu) == 0x0Cu || (b & 0x03u) == 0x03u) { R(zjoy1_pressed_bits + x) = (uint8_t)(b & 0xF0u); }
    }
}

/* ---- the NMI ----------------------------------------------------------------- */

static void nmi(Mm3Machine *m)
{
    int x;
    /* The NMI is taken at line 241, dot 1; its first write lands 44 cycles
     * on (measured in fceux): the instruction under way and the interrupt
     * (15), then PHP PHA TXA PHA TYA PHA (16). */
    m->line = LINE_NMI;
    m->dot = 1u;
    g_timed = 1;
    ++m->frame;
    cycles(m, 15u + 16u + 4u);
    (void)RD(0x2002);
    TW(3u + 2u + 4u, 0x2000, R(zppu_ctrl) & 0x7Fu);
    TW(2u + 4u, 0x2001, 0u);
    cycles(m, 3u + 3u);
    if ((R(zscreen_pause_flag) | R(z9A)) == 0u) {
        cycles(m, 2u + 3u + 3u + 3u + 3u + 3u + 3u + 3u);
        R(zscreen_xcoord) = R(zscreen_xcoord_undo);
        R(znametable) = R(znametable_undo);
        R(zirq_index) = R(zirq_index_undo);
        if (R(zirq_scanline_flag) == 0u) {
            cycles(m, 2u + 3u + 3u);
            R(zscanline) = R(zscanline_undo);
        } else {
            cycles(m, 3u);
        }
        cycles(m, 2u + 4u + 2u + 4u + 513u);          /* OAM DMA */
        WR(0x4014, 0x02u);
        cycles(m, 3u);
        if (R(zscreen_update_flag) != 0u) { cycles(m, 2u); mm3_screen_update_init(m); }
        else                              { cycles(m, 3u); }
        cycles(m, 3u);
        if (R(zdraw_vertical_flag) != 0u) {
            TW(2u + 3u + 2u + 2u + 4u, 0x2000, (R(zppu_ctrl) & 0x7Fu) | 0x04u);
            cycles(m, 2u + 3u + 6u);
            R(zdraw_vertical_flag) = 0u;
            screen_update(m, 0u);
            TW(3u + 2u + 4u, 0x2000, R(zppu_ctrl) & 0x7Fu);
        } else {
            cycles(m, 3u);
        }
        cycles(m, 3u);
        if (R(zpalette_update_flag) != 0u) {
            unsigned i;
            cycles(m, 2u + 2u + 3u + 4u);
            R(zpalette_update_flag) = 0u;
            (void)RD(0x2002);
            TW(2u + 4u, 0x2006, 0x3Fu);
            TW(4u, 0x2006, 0x00u);
            cycles(m, 2u);
            for (i = 0u; i < 0x20u; ++i) {
                TW(4u + 4u, 0x2007, R(acurrent_background_palette + i));
                cycles(m, i < 0x1Fu ? 2u + 2u + 3u : 2u + 2u + 2u);
            }
            TW(2u + 4u, 0x2006, 0x3Fu);
            TW(4u, 0x2006, 0x00u);
            TW(4u, 0x2006, 0x00u);
            TW(4u, 0x2006, 0x00u);
        } else {
            cycles(m, 3u);
        }
    } else {
        cycles(m, 3u);
    }
    cycles(m, 3u + 2u + 3u + 4u);                     /* LDA zirq_index / CMP / BNE / LDA $2002 */
    (void)RD(0x2002);
    if (R(zirq_index) == 2u) {
        TW(3u + 4u, 0x2005, R(zirq_gemini_xcoord));
        TW(2u + 4u, 0x2005, 0u);
        cycles(m, 3u);
    } else {
        TW(3u + 4u, 0x2005, R(zscreen_xcoord));
        TW(3u + 4u, 0x2005, R(zscreen_ycoord));
    }
    TW(3u + 4u, 0x2001, R(zppu_mask));
    TW(3u + 2u + 3u + 4u, 0x2000, (R(znametable) & 3u) | R(zppu_ctrl));
    cycles(m, 6u + 3u);
    if (R(zchr_bank_select_index) != 0u) {
        unsigned i;
        cycles(m, 2u + 2u + 3u);
        R(zchr_bank_select_index) = 0u;
        for (i = 0u; i < 6u; ++i) {
            TW(4u, 0x8000, i);
            TW(4u + 4u, 0x8001, R(zchr_bank_data + i));
            cycles(m, i < 5u ? 2u + 2u + 3u : 2u + 2u + 2u);
        }
    } else {
        cycles(m, 3u);
    }
    cycles(m, 6u);
    TW(3u + 4u, 0x8000, R(zbank_select));
    TW(3u + 4u, 0xC000, R(zscanline));
    TW(4u, 0xC001, R(zscanline));
    TW(3u + 5u, 0xE000u + R(zirq_flag), R(zscanline));
    if (R(zirq_flag) != 0u) {
        uint8_t xi = R(zirq_index);
        if (R(zirq_scanline_flag) != 0u && R(zscanline) >= R(zirq_scanline)) { xi = 1u; }
        R(zirq_pointer) = RD(IRQ_LO_POINTERS + xi);
        R(zirq_pointer + 1u) = RD(IRQ_HI_POINTERS + xi);
    }
    g_timed = 0;
    ++R(znmi_frame);
    R(zthread_handle_flag) = 0xFFu;
    for (x = 0; x < 16; x += 4) {
        if (R(zthread_flag + x) == 1u && --R(zthread_timer + x) == 0u) { R(zthread_flag + x) = 4u; }
    }
    /* _nmi_handle_audio, on the way out: _audio_bankswitch. */
    WR(0x8000, 6u);
    WR(0x8001, 0x16u);
    WR(0x8000, 7u);
    WR(0x8001, 0x17u);
    m->audio.apu_n = 0u;
    {   /* (the thread's Y: the RTI goes to _nmi_handle_audio; the scheduler's
         * idle loop's, when the capture gives it: MM3_LAG_AUDIO_Y) */
        uint8_t y = m->thread_y;
        unsigned i;
        for (i = 0u; i < m->nlags && m->lags[i].frame + 1u <= m->frame; ++i) {
            if (m->lags[i].place == MM3_LAG_AUDIO_Y && m->lags[i].frame + 1u == m->frame) { y = m->lags[i].slot; }
        }
        mm3_audio_nmi(&m->audio, y);
    }
    m->thread_y = 0u;
    R(zaudio_bankswitching) = 0u;
    mm3_bankswitch(m);
    m->irq_seen[0] = R(0x69u);                        /* (for a frame whose IRQs beat the thread) */
    m->irq_seen[1] = R(0x6Au);
    m->irq_seen[2] = R(0x6Bu);
    m->irq_seen[3] = R(zscanline);
}

/* ---- the IRQ ----------------------------------------------------------------- */


/* Writes in the IRQ handlers take effect at the instruction's last cycle:
 * `cycles(m, n)` then the write. */
#define IW(n, a, v) do { cycles(m, (n)); WR((a), (v)); } while (0)

/* _irq_weapons_menu ($C152): the menu's top, its nametable from line 0. */
static void irq_menu(Mm3Machine *m)
{                     /* the menu's top: its nametable from line 0 */
    cycles(m, 3u + 2u);                            /* LDA zirq_index / CMP #$0B */
    if (R(zirq_index) != 0x0Bu) {
        cycles(m, 2u);
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 4u, 0x2006, R(zirq_nametable_address));
        IW(2u + 4u, 0x2006, 0xC0u);
        IW(3u + 2u + 2u + 2u + 2u + 4u, 0x2000, ((R(zirq_nametable_address) >> 2) & 3u) | 0x98u);
    } else {
        cycles(m, 3u);
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x20u);
        IW(2u + 4u, 0x2006, 0x00u);
        IW(2u + 4u, 0x2000, 0x98u);
    }
    IW(2u + 4u, 0x2005, 0u);
    IW(4u, 0x2005, 0u);
    }

/* _chr_bankswitch ($FF45) from an IRQ handler: the six CHR banks, timed. */
static void irq_chr_bankswitch(Mm3Machine *m)
{
    unsigned i;
    cycles(m, 6u + 2u + 3u);                          /* JSR, LDX #0, STX $1B */
    R(zchr_bank_select_index) = 0u;
    for (i = 0u; i < 6u; ++i) {
        IW(4u, 0x8000, i);
        IW(4u + 4u, 0x8001, R(zchr_bank_data + i));
        cycles(m, 2u + 2u + (i < 5u ? 3u : 2u));
    }
    cycles(m, 6u);
}

/* The menu's pointer ($C4C9/$C4DB) for the next split. */
static void irq_next(Mm3Machine *m, unsigned index)
{
    R(zirq_pointer) = RD(IRQ_LO_POINTERS + index);
    R(zirq_pointer + 1u) = RD(IRQ_HI_POINTERS + index);
}

static void irq(Mm3Machine *m, int line)
{
    uint16_t h;
    m->line = (int16_t)line;
    m->dot = 260u;
    g_timed = 1;
    /* The instruction under way (about 5 cycles on the lines measured), the
     * interrupt (7), PHP PHA TXA PHA TYA PHA (16). */
    cycles(m, 5u + 7u + 16u);
    IW(4u, 0xE000, 0u);
    IW(4u, 0xE001, 0u);
    cycles(m, 5u);                                     /* JMP (zirq_pointer) */
    h = (uint16_t)(R(zirq_pointer) | (R(zirq_pointer + 1u) << 8));
    if (h == H_IRQ_3_SPLITS_1) {
        uint8_t a, c;
        (void)RD(0x2002);
        cycles(m, 4u + 3u + 2u + 2u + 2u);
        a = (uint8_t)(R(zscreen_xcoord) ^ 0xFFu);
        c = (uint8_t)(a == 0xFFu);                     /* ADC #$01 carries out of $FF */
        R(zirq_pointer) = (uint8_t)(a + 1u);
        cycles(m, 3u + 3u + 2u + 2u + 2u + 3u);
        R(zirq_pointer + 1u) = (uint8_t)(((R(znametable) ^ 0xFFu) + c) & 1u);
        cycles(m, 3u + 2u + 3u);
        IW(4u, 0x2000, (R(zppu_ctrl) & 0xFCu) | R(zirq_pointer + 1u));
        IW(3u + 4u, 0x2005, R(zirq_pointer));
        IW(2u + 4u, 0x2005, 0x58u);
        IW(2u + 4u, 0xC000, 0x40u);
        R(zirq_pointer) = RD(IRQ_3_SPLITS_2_LO);
        R(zirq_pointer + 1u) = RD(IRQ_3_SPLITS_2_HI);
        return;                                        /* _irq_next: no disable */
    }
    if (h == H_IRQ_3_SPLITS_2) {
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 2u + 2u + 2u + 2u + 4u, 0x2006, ((R(znametable) & 1u) << 2) | 0x22u);
        IW(3u + 2u + 2u + 2u + 2u + 2u + 4u, 0x2006, ((R(zscreen_xcoord) >> 3) & 0x1Fu) | 0x60u);
        IW(3u + 2u + 3u + 4u, 0x2000, (R(znametable) & 3u) | R(zppu_ctrl));
        IW(3u + 4u, 0x2005, R(zscreen_xcoord));
        IW(2u + 4u, 0x2005, 0x98u);
        IW(3u + 4u, 0xE000, 0x98u);                    /* JMP _irq_done: STA irq_disable */
        return;
    }
    if (h == H_IRQ_WEAPONS_MENU) { irq_menu(m); return; }   /* JMP $C4BD: no disable */
    if (h == H_IRQ_GEMINI) {                           /* Gemini Man's water: the rest of the screen scrolled */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 4u, 0x2005, R(zscreen_xcoord));
        IW(2u + 4u, 0x2005, 0u);
        cycles(m, 3u);                                 /* LDA zirq_scanline_flag */
        if (R(zirq_scanline_flag) != 0u) {             /* the menu below it */
            cycles(m, 2u + 3u + 2u + 2u);
            IW(4u, 0xC000, (uint8_t)(R(zirq_scanline) - 0x9Fu));
            R(zirq_pointer) = RD(IRQ_LO_POINTERS + 1u);
            R(zirq_pointer + 1u) = RD(IRQ_HI_POINTERS + 1u);
            cycles(m, 4u + 3u + 4u + 3u + 3u);
            return;                                    /* JMP $C4BD: no disable */
        }
        cycles(m, 3u + 3u);                            /* BEQ, JMP _irq_done */
        h = H_IRQ_DONE;
    }
    if (h == 0xC1C1u) {                                /* _irq_giant_metall_1 (Wily 1's) */
        uint8_t xi = R(zirq_index);
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x28u);
        IW(2u + 4u, 0x2006, 0x00u);
        IW(3u + 2u + 4u, 0x2000, R(zppu_ctrl) | 2u);
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        IW(2u + 2u + 3u + 4u, 0xC000, (uint8_t)(0xB0u - R(zscanline)));
        if (R(zirq_scanline_flag) != 0u && R(zirq_scanline) == 0xB0u) { xi = 0u; }
        irq_next(m, 1u + xi);
        return;
    }
    if (h == 0xC200u) {                                /* _irq_giant_metall_2 */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x22u);
        IW(2u + 4u, 0x2006, 0xC0u);
        IW(3u + 4u, 0x2000, R(zppu_ctrl));
        IW(2u + 4u, 0x2005, 0u);
        IW(2u + 4u, 0x2005, 0xB0u);
        if (R(zirq_scanline_flag) != 0u) {
            IW(3u + 2u + 3u + 2u + 2u + 4u, 0xC000, (uint8_t)(R(zirq_scanline) - 0xB0u));
            irq_next(m, 1u);
            return;
        }
        cycles(m, 3u + 3u + 3u);                       /* BEQ, JMP, JMP */
        h = H_IRQ_DONE;
    }
    if (h == 0xC235u) {                                /* _irq_5: the top line's scroll */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x20u);
        IW(3u + 2u + 2u + 2u + 2u + 2u + 4u, 0x2006, (R(zscreen_xcoord) >> 3) & 0x1Fu);
        IW(3u + 2u + 4u, 0x2000, R(zppu_ctrl) & 0xFCu);
        IW(3u + 4u, 0x2005, R(zscreen_xcoord));
        IW(2u + 4u, 0x2005, 0u);
        IW(2u + 2u + 3u + 4u, 0xC000, (uint8_t)(0xC0u - R(zscanline)));
        irq_next(m, 6u);
        return;
    }
    if (h == 0xC26Fu) {                                /* _irq_6 */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x23u);
        IW(3u + 2u + 2u + 2u + 2u + 2u + 4u, 0x2006, (R(zscreen_xcoord) >> 3) & 0x1Fu);
        IW(3u + 2u + 4u, 0x2000, R(zppu_ctrl) & 0xFCu);
        IW(3u + 4u, 0x2005, R(zscreen_xcoord));
        IW(2u + 4u, 0x2005, 0xC0u);
        cycles(m, 3u);
        h = H_IRQ_DONE;
    }
    if (h == 0xC302u) {                                /* _irq_wily3_1: the water's wave */
        uint8_t y = R(zirq_wily3_moving_index);
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 3u + 4u + 2u + 4u + 4u, 0x2005,
           (uint8_t)((R(zirq_xcoord_1) ^ RD(0xC4ECu + y)) + RD(0xC4EFu + y)));
        IW(4u + 4u, 0x2005, RD(0xC4F2u + y));
        IW(2u + 4u, 0xC000, 0x0Eu);
        irq_next(m, 0x0Au);
        return;
    }
    if (h == 0xC32Bu) {                                /* _irq_wily3_2 */
        uint8_t y = R(zirq_wily3_moving_index);
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 2u + 4u, 0x2005, 0u);
        IW(4u + 4u, 0x2005, RD(0xC4F5u + y));
        cycles(m, 5u + 3u + 2u);
        if (++R(zirq_wily3_moving_index) != 3u) {
            IW(2u + 2u + 4u, 0xC000, 0x20u);
            irq_next(m, 9u);
            return;
        }
        R(zirq_wily3_moving_index) = 0u;
        cycles(m, 3u + 2u + 3u + 3u);
        if (R(zirq_scanline_flag) != 0u) {
            IW(2u + 3u + 2u + 2u + 4u, 0xC000, (uint8_t)(R(zirq_scanline) - 0xA0u));
            irq_next(m, 1u);
            return;
        }
        cycles(m, 3u + 3u);
        h = H_IRQ_DONE;
    }
    if (h == 0xC375u) {                                /* _irq_gamma_1 */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x21u);
        IW(2u + 4u, 0x2006, 0x40u);
        IW(3u + 2u + 4u, 0x2000, R(zppu_ctrl) & 0xFCu);
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        IW(2u + 4u, 0xC000, 0x4Cu);
        irq_next(m, 0x0Cu);
        return;
    }
    if (h == 0xC3A3u) {                                /* _irq_gamma_2 */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 4u, 0x2005, R(zirq_xcoord_2));
        IW(2u + 4u, 0x2005, 0u);
        if (R(zirq_scanline_flag) != 0u) {
            IW(3u + 2u + 3u + 2u + 2u + 4u, 0xC000, (uint8_t)(R(zirq_scanline) - 0xA0u));
            irq_next(m, 1u);
            return;
        }
        cycles(m, 3u + 3u + 3u);
        h = H_IRQ_DONE;
    }
    if (h == 0xC3CCu) {                                /* _irq_wily_machine_3_1 */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 2u + 2u + 2u + 4u, 0x2006, (uint8_t)((R(zirq_nametable) << 2) | 0x20u));
        IW(3u + 2u + 2u + 2u + 2u + 4u, 0x2006, (uint8_t)((R(zirq_xcoord_2) >> 3) | 0xE0u));
        IW(3u + 4u, 0x2005, R(zirq_xcoord_2));
        IW(3u + 4u, 0x2005, R(zscanline));
        IW(3u + 3u + 4u, 0x2000, R(zppu_ctrl) | R(zirq_nametable));
        IW(2u + 2u + 3u + 4u, 0xC000, (uint8_t)(0xAEu - R(zscanline)));
        irq_next(m, 0x0Eu);
        return;
    }
    if (h == 0xC408u) {                                /* _irq_wily_machine_3_2 */
        uint8_t xr = 0u;
        cycles(m, 3u);
        if (R(zirq_scanline_flag) != 0u) {
            xr = (uint8_t)(R(zirq_scanline) - 0xB0u);
            cycles(m, 2u + 3u + 2u + 2u + 2u);
            if (xr == 0u) { cycles(m, 2u + 3u); irq_menu(m); return; }
            cycles(m, 3u);
        } else {
            cycles(m, 3u);
        }
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(2u + 4u, 0x2006, 0x22u);
        IW(2u + 4u, 0x2006, 0xC0u);
        IW(3u + 2u + 4u, 0x2000, R(zppu_ctrl) & 0xFCu);
        IW(2u + 4u, 0x2005, 0u);
        IW(4u, 0x2005, 0u);
        if (R(zirq_scanline_flag) != 0u) {
            IW(3u + 2u + 4u, 0xC000, xr);
            irq_next(m, 1u);
            return;
        }
        cycles(m, 3u + 3u + 3u);
        h = H_IRQ_DONE;
    }
    if (h == 0xC44Au) {                                /* _irq_ending_1 */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 4u, 0x2005, R(zirq_xcoord_1));
        IW(2u + 4u, 0x2005, 0u);
        IW(2u + 4u, 0xC000, 0x30u);
        irq_next(m, 0x10u);
        return;
    }
    if (h == 0xC469u) {                                /* _irq_ending_2: the lower part's CHR */
        (void)RD(0x2002);
        cycles(m, 4u);
        IW(3u + 4u, 0x2005, R(zirq_xcoord_2));
        IW(2u + 4u, 0x2005, 0u);
        IW(3u + 2u + 3u + 4u, 0x2000, (uint8_t)((R(zppu_ctrl) & 0xFCu) | R(zirq_nametable)));
        R(zchr_bank_data) = 0x66u;
        R(zchr_bank_data + 1u) = 0x72u;
        cycles(m, 2u + 3u + 2u + 3u);
        irq_chr_bankswitch(m);
        IW(3u + 4u, 0x8000, R(zbank_select));
        R(zchr_bank_data) = 0x78u;
        R(zchr_bank_data + 1u) = 0x7Au;
        ++R(zchr_bank_select_index);
        cycles(m, 2u + 3u + 2u + 3u + 5u + 3u);
        h = H_IRQ_DONE;
    }
    if (h == 0xC49Cu) {                                /* _irq_dialog: the text's CHR below the line */
        uint8_t e8 = R(zchr_bank_data), e9 = R(zchr_bank_data + 1u);
        R(zchr_bank_data) = 0x66u;
        R(zchr_bank_data + 1u) = 0x72u;
        cycles(m, 3u + 3u + 3u + 3u + 2u + 3u + 2u + 3u);
        irq_chr_bankswitch(m);
        IW(3u + 4u, 0x8000, R(zbank_select));
        R(zchr_bank_data + 1u) = e9;
        R(zchr_bank_data) = e8;
        ++R(zchr_bank_select_index);
        cycles(m, 4u + 3u + 4u + 3u + 5u);
        h = H_IRQ_DONE;
    }
    if (h != H_IRQ_DONE) { (void)MM3_FAULT_WHAT(m, h); }              /* a handler not lifted yet */
    IW(4u, 0xE000, 0u);
}

/* The rest of the frame: the scanlines the MMC3 counter clocks on, the
 * IRQs it raises. */
static void finish_frame_irqs(Mm3Machine *m);
static const uint16_t k_irq_vars[4] = { 0x69u, 0x6Au, 0x6Bu, zscanline };

static void finish_frame(Mm3Machine *m)
{
    uint8_t kept[4];
    int stale = 0, v;
    unsigned j;
    for (j = 0u; j < m->nlags && m->lags[j].frame <= m->frame; ++j) {
        if (m->lags[j].place == MM3_LAG_IRQ_STALE && m->lags[j].frame == m->frame) { stale = 1; }
    }
    if (stale) {                                      /* the ROM's IRQs came first: the NMI's values */
        for (v = 0; v < 4; ++v) { kept[v] = R(k_irq_vars[v]); R(k_irq_vars[v]) = m->irq_seen[v]; }
    }
    finish_frame_irqs(m);
    if (stale) {
        for (v = 0; v < 4; ++v) { R(k_irq_vars[v]) = kept[v]; }
    }
}

static void finish_frame_irqs(Mm3Machine *m)
{
    /* The MMC3's counter, replayed in time order from the frame's start:
     * it clocks at dot 260 of each line rendering is on for, and the
     * latch/reload/enable writes (the NMI's, the handlers') count only once
     * their time has come. */
    Mm3Mmc3 c = m->frame_regs.mapper;
    uint8_t mask = m->frame_regs.mask, ctrl = m->frame_regs.ctrl;
    unsigned i = 0u;
    int line;
    for (line = -1; line < 240; ++line) {
        /* A12 rises once a line where the pattern tables differ: at the
         * sprites' fetch (dot 260) for BG $0000 / sprites $1000, at the next
         * line's BG fetch (dot 324) the other way round; with both tables
         * the same it never stays low long enough to count ($2000 = $99:
         * the Wily Machine's split, its last IRQ never comes). */
        long at = (long)line * 341L + 260L;
        int clk;
        while (i < m->nwrites && (long)m->writes[i].line * 341L + m->writes[i].dot <= at) {
            const Mm3VideoWrite *w = &m->writes[i++];
            if (w->addr == 0x2001u) { mask = w->val; }
            else if (w->addr == 0x2000u) { ctrl = w->val; }
            else if (w->addr >= 0xC000u) { mm3_mmc3_write(&c, w->addr, w->val); }
        }
        clk = (ctrl & 0x18u) == 0x08u;
        if ((ctrl & 0x18u) == 0x10u) {                /* BG $1000: the edge comes at dot 324 */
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
            irq(m, line);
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

void mm3_machine_render(const Mm3Machine *m, uint8_t *out_rgba)
{
    static Mm3VideoLine lines[240];
    Mm3VideoRegs r = m->frame_regs;
    mm3_video_frame(&r, m->writes, m->nwrites, lines);
    mm3_video_render_ex(m->ciram, m->palette, &m->rom, lines, m->oam, m->spill.shown, m->spill.shown_n,
                        mm3_video_nolimit, out_rgba);
}

/* ---- threads ----------------------------------------------------------------- */

/* The scheduler after an NMI: thread 0 is ready (flag 4); it runs again
 * (flag 2) after the joypad is read (zthread_joy_flag 0). */
static void resume_thread0(Mm3Machine *m)
{
    R(zthread_handle_flag) = 0u;
    if (R(zthread_flag) < 4u) { (void)MM3_FAULT(m); return; }
    R(zthread_joy_flag) = 0u;
    R(zthread_flag) = 2u;
    joy(m);
}

void mm3_thread_wait(Mm3Machine *m)
{
    R(zthread_jump_pointer) = 1u;
    R(zthread_timer) = 1u;
    R(zthread_flag) = 1u;
    R(zthread_handle_flag) = 0u;                      /* _thread_mainloop, waiting */
    finish_frame(m);
    m->pads = m->io.frame != NULL ? m->io.frame(m->io.user, m) : 0u;
    m->frame_regs = m->regs;
    m->nwrites = 0u;
    nmi(m);
    resume_thread0(m);
    /* The thread's writes follow the NMI's, however long it ran. */
    if (m->line < LINE_THREAD) {
        m->line = LINE_THREAD;
        m->dot = 0u;
    }
}

void mm3_lag(Mm3Machine *m, uint8_t place, uint8_t slot)
{
    unsigned i;
    for (i = 0u; i < m->nlags && m->lags[i].frame <= m->frame; ++i) {
        const Mm3Lag *l = &m->lags[i];
        if (l->frame != m->frame || l->place >= MM3_LAG_AUDIO_Y) { continue; }
        if (l->place == MM3_LAG_LOGIC) {
            if (place != MM3_LAG_DRAW || slot != 0xFEu) { return; }
        } else if (l->place != place || l->slot != slot) {
            return;
        }
        finish_frame(m);
        if (m->io.frame != NULL) { (void)m->io.frame(m->io.user, m); }
        m->frame_regs = m->regs;
        m->nwrites = 0u;
        nmi(m);                                       /* RTI: $90 stays $FF */
        if (m->line < LINE_THREAD) {
            m->line = LINE_THREAD;
            m->dot = 0u;
        }
        return;
    }
}

void mm3_thread_timer(Mm3Machine *m, uint8_t x)
{
    do { mm3_thread_wait(m); } while (--x != 0u);
}

/* ---- reset ------------------------------------------------------------------- */

void mm3_machine_reset(Mm3Machine *m, const Mm3Rom *rom, const Mm3Io *io)
{
    unsigned i;
    memset(m, 0, sizeof *m);
    m->spawn_only = -1;
    m->spawn_from = -1;
    m->wily = -1;
    m->rom = *rom;
    m->io = *io;
    m->audio.ram = m->ram;
    m->audio.prg = rom->prg;
    m->line = LINE_THREAD;
    WR(0x2000, 0x08u);
    WR(0x2001, 0x00u);
    for (i = 0u; i < 16u; ++i) {                       /* $2006 pairs of $10 and $00 */
        uint8_t a = (i & 1u) ? 0x00u : 0x10u;
        WR(0x2006, a);
        WR(0x2006, a);
    }
    for (i = 0u; i < 0x700u; ++i) { m->ram[i] = 0u; }  /* $0000-$06FF; $0700-$07FF as power-on left it */
    R(z01) = 7u;
    for (i = 0u; i < 8u; ++i) { R(zsfx_queue + i) = 0x88u; }
    R(zppu_mask) = 0x18u;
    WR(0xA000, 0u);
    R(zbank_data_1_undo) = 0x1Cu;
    R(zbank_data_2_undo) = 0x1Du;
    mm3_bankswitch(m);
    R(zchr_bank_data + 0u) = 0x40u;
    R(zchr_bank_data + 1u) = 0x42u;
    R(zchr_bank_data + 2u) = 0x00u;
    R(zchr_bank_data + 3u) = 0x01u;
    R(zchr_bank_data + 4u) = 0x0Au;
    R(zchr_bank_data + 5u) = 0x0Bu;
    mm3_chr_bankswitch_update(m);
    mm3_objects_clear_oam(m);
    mm3_init_ppu(m, 0x20u, 0u, 0u);
    mm3_init_ppu(m, 0x24u, 0u, 0u);
    /* _thread_jumpset(0) with the main thread; the scheduler starts it at
     * once (flag 8: a jump, no joypad read). */
    R(zthread_jump_pointer) = 0xD0u;
    R(zthread_jump_pointer + 1u) = 0xC8u;
    R(zthread_pointer) = 0xD0u;
    R(zthread_pointer + 1u) = 0xC8u;
    R(zthread_flag) = 8u;
    R(zppu_ctrl) = 0x88u;
    R(zthread_handle_flag) = 0u;
    R(zthread_joy_flag) = 0u;
    R(zthread_flag) = 2u;
}
