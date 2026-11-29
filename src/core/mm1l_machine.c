/* mm1l_machine.c -- the machine the lifted Mega Man 1 runs on.  See
 * mm1l_machine.h; the routines are MM1's fixed bank (bank 7), transcribed
 * from the ROM with the lsmmega disassembly's names (third_party/
 * mm1_lsmmega), cited by bank:address. */
#include "core/mm1l_machine.h"
#include "core/mm1l_ram.h"

#include <setjmp.h>
#include <string.h>

#include "core/mm1l_audio.h"

#define LINE_NMI      (-21)           /* the NMI: taken on line 241 */
#define LINE_THREAD   (-2)            /* the main code's writes: not timed (rendering is off for them) */

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define WR(a, v)  mm1l_wr(m, (uint16_t)(a), (uint8_t)(v))

/* ---- the cartridge ----------------------------------------------------------- */

static uint32_t crc32(const uint8_t *p, unsigned long n)
{
    uint32_t c = 0xFFFFFFFFu;
    unsigned long i;
    int k;
    for (i = 0u; i < n; ++i) {
        c ^= p[i];
        for (k = 0; k < 8; ++k) { c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    }
    return ~c;
}

static void say(char *err, unsigned long len, const char *what)
{
    unsigned long i;
    if (err == NULL || len == 0u) { return; }
    for (i = 0u; i + 1u < len && what[i] != '\0'; ++i) { err[i] = what[i]; }
    err[i] = '\0';
}

const uint8_t *mm1l_rom_bind(const uint8_t *ines, unsigned long len, char *err, unsigned long err_len)
{
    if (len < 16u || memcmp(ines, "NES\x1A", 4) != 0) { say(err, err_len, "not an iNES image"); return NULL; }
    if (((ines[6] >> 4) | (ines[7] & 0xF0u)) != 2u || ines[4] != 8u || ines[5] != 0u) {
        say(err, err_len, "not Mega Man 1 (mapper 2, 8 x 16 KB PRG, CHR-RAM)");
        return NULL;
    }
    if (len < 16u + MM1L_PRG_SIZE || crc32(ines + 16, MM1L_PRG_SIZE) != MM1L_PRG_CRC32) {
        say(err, err_len, "not the US Mega Man 1 dump (PRG CRC-32 6EE4BB0A)");
        return NULL;
    }
    return ines + 16;
}

/* ---- the bus ------------------------------------------------------------------ */

static void end_frame(Mm1lMachine *m);
static void end_frame_no_nmi(Mm1lMachine *m);

void mm1l_fault(Mm1lMachine *m, uint32_t where)
{
    if (m->faults < 8u) { m->fault_pc[m->faults] = where; }
    ++m->faults;
    m->stop = 1;
    if (m->exit_jmp != NULL) { longjmp(*(jmp_buf *)m->exit_jmp, 1); }
}

static void log_write(Mm1lMachine *m, uint16_t addr, uint8_t v)
{
    if (m->nwrites < MM1L_MAX_VIDEO_WRITES) {
        Mm3VideoWrite *w = &m->writes[m->nwrites++];
        w->line = m->line;
        w->dot = m->dot;
        w->addr = addr;
        w->val = v;
        w->thread = (uint8_t)!m->in_nmi;
    }
    /* (a full log: the frame's later writes are not drawn -- rendering is off
     * through such a draw) */
}

static void cycles(Mm1lMachine *m, unsigned c)
{
    unsigned d;
    if (!m->in_nmi) { return; }
    d = m->dot + 3u * c;
    while (d >= 341u) { d -= 341u; ++m->line; }
    m->dot = (uint16_t)d;
}

static unsigned ciram_index(unsigned a)
{
    return ((a >> 10) & 1u) * 0x400u + (a & 0x3FFu);  /* vertical mirroring (the header's) */
}

uint8_t mm1l_rd(Mm1lMachine *m, uint16_t addr)
{
    if (addr < 0x2000u) { return m->ram[addr & 0x7FFu]; }
    if (addr >= 0xC000u) { return m->prg[7u * 0x4000u + (addr - 0xC000u)]; }
    if (addr >= 0x8000u) { return m->prg[(unsigned)m->bank * 0x4000u + (addr - 0x8000u)]; }
    if (addr < 0x4000u) {
        uint16_t r = (uint16_t)(0x2000u | (addr & 7u));
        if (r == 0x2002u) {
            m->regs.w = 0u;
            if (!(m->regs.ctrl & 0x80u)) { return 0x80u; }   /* (NMIs off: the reset's vblank waits) */
            /* NMIs on: the main code mid-frame (vblank flag clear) or the NMI
             * (set, cleared by the read): the status over the open bus */
            m->ppu_latch = (uint8_t)((m->in_nmi ? 0x80u : 0u) | (m->ppu_latch & 0x1Fu));
            return m->ppu_latch;
        }
        if (r == 0x2007u) {                            /* the read buffer (palette reads are not made) */
            unsigned a = m->regs.v & 0x3FFFu;
            uint8_t v = m->read_buf;
            if (a < 0x2000u) { m->read_buf = m->chr[a]; }
            else if (a < 0x3F00u) { m->read_buf = m->ciram[ciram_index(a)]; }
            else { mm1l_fault(m, 0x072007u); }
            m->regs.v = (uint16_t)((m->regs.v + ((m->regs.ctrl & 0x04u) ? 32u : 1u)) & 0x7FFFu);
            m->ppu_latch = v;
            return v;
        }
        if (r == 0x2004u) { return 0xFFu; }   /* (mid-frame, rendering: the sprite evaluation's $FF, fceux's newppu) */
        return m->ppu_latch;                           /* the write-only registers: the open bus */
    }
    return 0u;
}

static void vram_write(Mm1lMachine *m, uint8_t v)
{
    unsigned a = m->regs.v & 0x3FFFu;
    if (a >= 0x3F00u) {
        unsigned i = a & 0x1Fu;
        if ((i & 0x13u) == 0x10u) { i &= 0x0Fu; }
        m->palette[i] = (uint8_t)(v & 0x3Fu);
    } else if (a >= 0x2000u) {
        m->ciram[ciram_index(a)] = v;
    } else {
        m->chr[a] = v;                                 /* CHR-RAM */
    }
    m->regs.v = (uint16_t)((m->regs.v + ((m->regs.ctrl & 0x04u) ? 32u : 1u)) & 0x7FFFu);
}

void mm1l_wr(Mm1lMachine *m, uint16_t addr, uint8_t v)
{
    if (addr < 0x2000u) {
        m->ram[addr & 0x7FFu] = v;
    } else if (addr < 0x4000u) {
        uint16_t r = (uint16_t)(0x2000u | (addr & 7u));
        if (!m->in_nmi) { mm1l_sync(m); }
        ++m->nppu;
        m->ppu_latch = v;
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
        m->ppu_latch = m->oam[255];                    /* (the DMA's last $2004 write) */
        m->nppu += 256u;                               /* (the DMA's writes to $2004: fceux's count has them) */
    } else if (addr >= 0x8000u) {
        /* UxROM: any write selects the 16 KB bank at $8000 (MM1 writes it
         * through the table at $C000-$C007, whose byte is the value). */
        m->bank = (uint8_t)(v & RD(addr) & 7u);
    }
}

/* ---- the NMI (7:D4A8) ------------------------------------------------------------- */

void mm1l_nmi_disable(Mm1lMachine *m)
{
    R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) & 0x7Fu);
    cycles(m, 3u + 2u + 2u + 4u);
    WR(0x2000, R(Z_PPU_CTRL));
    R(Z_PPU_MASK) = (uint8_t)(R(Z_PPU_MASK) & 0xE7u);
    cycles(m, 3u + 2u + 2u + 4u);
    WR(0x2001, R(Z_PPU_MASK));
    cycles(m, 6u);
}

/* 7:D5AB _object_tiles_update (A = $5E: $FF the Yellow Devil's pairs);
 * 7:D5AF _init_object_tiles: $5E bytes from $0382 to the PPU at $0380. */
void mm1l_init_object_tiles(Mm1lMachine *m)
{
    uint8_t x = 0u;
    cycles(m, 8u);
    WR(0x2006, R(A_OBJ_PPU_ADDR));
    cycles(m, 8u);
    WR(0x2006, R(A_OBJ_PPU_ADDR + 1u));
    do {
        cycles(m, 8u);
        WR(0x2007, R(A_OBJ_PPU_DATA + x));
        ++x;
        cycles(m, 9u);
    } while (--R(Z_OBJ_TILES_SIZE) != 0u);
}

static void object_tiles_update(Mm1lMachine *m)
{
    uint8_t x = 0u, y = 0u;
    if (R(Z_OBJ_TILES_SIZE) != 0xFFu) {
        mm1l_init_object_tiles(m);
        return;
    }
    /* 7:D5C9 _object_tiles_update_yellow_devil */
    for (;;) {
        cycles(m, 10u);
        WR(0x2006, R(A_OBJ_PPU_ADDR + x));
        cycles(m, 8u);
        WR(0x2006, R(A_OBJ_PPU_ADDR + 1u + x));
        cycles(m, 8u);
        WR(0x2007, R(A_OBJ_PPU_DATA + 18u + y));
        cycles(m, 8u);
        WR(0x2007, R(A_OBJ_PPU_DATA + 19u + y));
        y = (uint8_t)(y + 2u);
        cycles(m, 8u);
        if ((y & 3u) != 0u) {
            unsigned lo = (unsigned)R(A_OBJ_PPU_ADDR + 1u + x) + 0x20u;
            R(A_OBJ_PPU_ADDR + 1u + x) = (uint8_t)lo;
            R(A_OBJ_PPU_ADDR + x) = (uint8_t)(R(A_OBJ_PPU_ADDR + x) + (lo >> 8));
            cycles(m, 24u);
            if (R(A_OBJ_PPU_ADDR + x) != 0u) { continue; }
        }
        x = (uint8_t)(x + 2u);
        cycles(m, 9u);
        if (--R(0xAA) == 0u) { break; }
    }
    R(Z_OBJ_TILES_SIZE) = 0u;
}

/* 7:D766 @attribute_update: the attribute byte at the entry Y, read
 * (through the read buffer), AND its mask, OR its bits, written back. */
static void attribute_update(Mm1lMachine *m, uint8_t y)
{
    uint8_t v;
    cycles(m, 8u);
    WR(0x2006, R(A_SCREEN_ATTR_ADDR + y));
    cycles(m, 8u);
    WR(0x2006, R(A_SCREEN_ATTR_ADDR + 1u + y));
    (void)RD(0x2007);
    v = RD(0x2007);
    v = (uint8_t)((v & R(A_SCREEN_ATTR_DATA + y)) | R(A_SCREEN_ATTR_DATA + 1u + y));
    cycles(m, 8u + 8u + 8u);
    WR(0x2006, R(A_SCREEN_ATTR_ADDR + y));
    cycles(m, 8u);
    WR(0x2006, R(A_SCREEN_ATTR_ADDR + 1u + y));
    cycles(m, 8u);
    WR(0x2007, v);
    cycles(m, 6u);
}

/* 7:D673 _screen_update: $1C = 0 nothing; bits 6-7 clear: that many 16x16
 * columns ($0300: address, $0302: 16 tiles, $0312: the attribute) drawn
 * down; $40: a row of 8 x 2 tiles across with its attributes; else ($80 |
 * n) n attribute updates (the stage select's cursor). */
void mm1l_screen_update(Mm1lMachine *m)
{
    uint8_t flag = R(Z_SCREEN_UPDATE);
    cycles(m, 3u + 2u);
    if (flag == 0u) {
        cycles(m, 3u);
        goto done;
    }
    if ((flag & 0xC0u) == 0u) {
        uint8_t x = 0u;
        R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) | 0x04u);
        cycles(m, 3u + 2u + 3u + 4u);
        WR(0x2000, R(Z_PPU_CTRL));
        R(0x0E) = (uint8_t)(A_SCREEN_PPU_DATA & 0xFFu);
        R(0x0F) = (uint8_t)(A_SCREEN_PPU_DATA >> 8);
        for (;;) {
            uint8_t y = 0u, a;
            R(0x0C) = x;
            R(0x0D) = 3u;
            a = (uint8_t)(((R(A_SCREEN_PPU_ADDR + 1u + x) & 0x80u) | R(A_SCREEN_PPU_ADDR + x)) & 0x83u);
            if (a == 0x83u) { R(0x0D) = 1u; }
            cycles(m, 30u);
            for (;;) {
                cycles(m, 8u);
                WR(0x2006, R(A_SCREEN_PPU_ADDR + x));
                cycles(m, 8u);
                WR(0x2006, R(A_SCREEN_PPU_ADDR + 1u + x));
                do {
                    uint16_t p = (uint16_t)(R(0x0E) | R(0x0F) << 8);
                    cycles(m, 5u);
                    WR(0x2007, RD((uint16_t)(p + y)));
                    ++y;
                    cycles(m, 2u + 2u + 3u + 3u);
                } while ((y & R(0x0D)) != 0u);
                cycles(m, 3u + 2u + 2u);
                if (R(0x0D) != 3u) { y = (uint8_t)(y + 2u); cycles(m, 4u); }
                cycles(m, 4u);
                if ((y & 0x0Fu) == 0u) { break; }
                ++R(A_SCREEN_PPU_ADDR + 1u + x);
                cycles(m, 10u);
            }
            cycles(m, 8u);
            WR(0x2006, R(A_SCREEN_ATTR_ADDR + x));
            cycles(m, 8u);
            WR(0x2006, R(A_SCREEN_ATTR_ADDR + 1u + x));
            cycles(m, 8u);
            WR(0x2007, R(A_SCREEN_ATTR_DATA + x));
            cycles(m, 8u);
            if (--R(Z_SCREEN_UPDATE) == 0u) { break; }
            R(0x0E) = (uint8_t)(R(0x0E) + 0x15u);
            x = (uint8_t)(R(0x0C) + 0x15u);
            cycles(m, 16u);
        }
        goto done;
    }
    if (flag == 0x40u) {
        /* 7:D710 @screen_update_vertical */
        uint8_t x = 0u;
        R(Z_SCREEN_UPDATE) = 0u;
        do {
            cycles(m, 8u);
            WR(0x2006, R(A_SCREEN_PPU_ADDR));
            cycles(m, 8u);
            WR(0x2006, R(A_SCREEN_PPU_ADDR + 1u));
            do {
                cycles(m, 8u);
                WR(0x2007, R(A_SCREEN_PPU_DATA + x));
                ++x;
                cycles(m, 7u);
            } while ((x & 7u) != 0u);
            R(A_SCREEN_PPU_ADDR + 1u) = (uint8_t)(R(A_SCREEN_PPU_ADDR + 1u) + 0x20u);
            R(A_SCREEN_ATTR_DATA + 1u) = R(A_SCREEN_ATTR_DATA + 1u + R(Z_SCREEN_UPDATE));
            cycles(m, 24u);
            attribute_update(m, 0u);
            ++R(Z_SCREEN_UPDATE);
            ++R(A_SCREEN_ATTR_ADDR + 1u);
            cycles(m, 16u);
        } while (x != 0x10u);
        R(Z_SCREEN_UPDATE) = 0u;
        return;
    }
    {
        /* 7:D750 @stage_select_screen_attribute */
        uint8_t x = (uint8_t)(flag & 0x0Fu), y = 0u;
        do {
            attribute_update(m, y);
            y = (uint8_t)(y + 4u);
            cycles(m, 12u);
        } while (--x != 0u);
        R(Z_SCREEN_UPDATE) = 0u;
        return;
    }
done:
    R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) & 0xFBu);
    cycles(m, 3u + 2u + 3u + 4u);
    WR(0x2000, R(Z_PPU_CTRL));
    cycles(m, 6u);
}

/* 7:D647 _palette_update_do: A's high nibble the count, bit 3 the half
 * ($3F00 / $3F10); from ($35); $3F00 0 0 after; $34 = 0. */
void mm1l_palette_update_do(Mm1lMachine *m, uint8_t a)
{
    uint8_t x = (uint8_t)(a & 0xF0u), y = 0u;
    uint16_t p = (uint16_t)(R(Z_PAL_ADDR) | R(Z_PAL_ADDR + 1u) << 8);
    cycles(m, 12u);
    WR(0x2006, 0x3Fu);
    cycles(m, 10u);
    WR(0x2006, (uint8_t)((a << 1) & 0x10u));
    do {
        cycles(m, 5u);
        WR(0x2007, RD((uint16_t)(p + y)));
        ++y;
        cycles(m, 7u);
    } while (--x != 0u);
    cycles(m, 6u);
    WR(0x2006, 0x3Fu);
    cycles(m, 4u);
    WR(0x2006, 0u);
    cycles(m, 4u);
    WR(0x2006, 0u);
    cycles(m, 4u);
    WR(0x2006, 0u);
    R(Z_PAL_TYPE) = 0u;
    cycles(m, 9u);
}

/* 7:D60A _palette_update: $37's low bits count frames between; bit 3 the
 * alternative palette else the original; at 0, the original again, and a
 * boss's show step ($3E 1-4) on. */
void mm1l_palette_update(Mm1lMachine *m)
{
    cycles(m, 7u);
    if ((R(Z_PAL_FLAG) & 7u) == 0u) {
        uint8_t x = R(Z_PAL_ORIG), y = R(Z_PAL_ORIG + 1u), t;
        if (R(Z_PAL_FLAG) & 8u) {
            x = R(Z_PAL_ALT);
            y = R(Z_PAL_ALT + 1u);
        }
        R(Z_PAL_ADDR) = x;
        R(Z_PAL_ADDR + 1u) = y;
        t = R(Z_PAL_TYPE);
        cycles(m, 20u);
        mm1l_palette_update_do(m, t);
        R(Z_PAL_TYPE) = t;
    }
    cycles(m, 7u);
    if (--R(Z_PAL_FLAG) != 0u) { return; }
    R(Z_PAL_ADDR) = R(Z_PAL_ORIG);
    R(Z_PAL_ADDR + 1u) = R(Z_PAL_ORIG + 1u);
    cycles(m, 15u);
    mm1l_palette_update_do(m, R(Z_PAL_TYPE));
    if (R(Z_BOSS_AI) != 0u && R(Z_BOSS_AI) < 5u) { ++R(Z_BOSS_AI); }
    cycles(m, 12u);
}

/* 7:D54C-D57C: the NMI's way out, every NMI: the sound (bank 4 in, the
 * farjsr leaving $42), the queue, the bank back, the random step. */
void mm1l_nmi_sound(Mm1lMachine *m)
{
    /* 7:D54C: the sound, bank 4 in (farjsr: $42 kept) */
    WR(0xC004, 4u);
    mm1l_audio_processing(m);                           /* 4:9000 _nmi_audio_processing */
    while (R(Z_QUEUE_PTR) != 0u) {                      /* 7:D554: the queue, last in first */
        uint8_t a = R(A_TRACK_QUEUE - 1u + R(Z_QUEUE_PTR));
        if (a < 0xFDu && a >= 0x33u) {
            m->carry = 1u;                             /* CMP #$33's */
        } else {
            mm1l_audio_track_queue(m, a, a == 0xFDu ? R(Z_FADE_RATE) : 0u);
        }
        --R(Z_QUEUE_PTR);
    }
    /* 7:D56E: the bank back, the random number */
    WR(0xC000u + R(Z_BANK), R(Z_BANK));
    R(Z_RANDOM) = (uint8_t)((uint8_t)((unsigned)((m->lag_override ? m->lag_0d : R(0x0D)) ^ R(Z_RANDOM)) +
                                      R(Z_NMI_FRAME) + m->carry) >> 1);
}

static void nmi(Mm1lMachine *m)
{
    int full = R(Z_NMI_WAIT) == 0u;
    m->in_nmi = 1;
    m->line = LINE_NMI;
    m->dot = 1u;
    cycles(m, 7u + 3u + 5u + 5u + 3u + 2u);            /* the interrupt, PHA/PHX/PHY, LDA $1F, BEQ */
    if (m->lag_override) { m->carry = m->lag_carry; }  /* (the main code's carry, as the sound may keep it) */
    if (full) {
        uint8_t scr, scx, ctrl;
        unsigned x = 4u;
        cycles(m, 6u);
        mm1l_nmi_disable(m);
        (void)RD(0x2002);
        cycles(m, 4u + 2u + 4u);
        WR(0x2003, 0u);
        cycles(m, 2u + 4u);
        WR(0x4014, 2u);
        cycles(m, 513u + 6u);
        mm1l_screen_update(m);
        cycles(m, 5u);
        if (R(Z_PAL_FLAG) != 0u) { cycles(m, 6u); mm1l_palette_update(m); }
        cycles(m, 5u);
        if (R(Z_OBJ_TILES_SIZE) != 0u) { cycles(m, 6u); object_tiles_update(m); }
        scr = R(Z_SCREEN);
        scx = R(Z_SCREEN_X);
        cycles(m, 16u);
        if (R(Z_FORCE_SCREEN_FLAG) != 0u) {
            R(Z_SCREEN) = R(Z_FORCE_SCREEN);
            R(Z_SCREEN_X) = R(Z_FORCE_SCREEN_X);
            cycles(m, 12u);
        }
        R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) & 0xFCu);
        ctrl = (uint8_t)((R(Z_SCREEN) & 1u) | R(Z_PPU_CTRL));
        cycles(m, 3u + 2u + 3u + 3u + 2u + 3u + 4u);
        WR(0x2000, ctrl);
        (void)RD(0x2002);
        cycles(m, 3u + 4u + 2u + 3u + 2u);
        if (R(Z_GUTS_STOMP) != 0u) {
            uint8_t a = R(Z_GUTS_STOMP);
            --R(Z_GUTS_STOMP);
            if (a & 1u) { x = (a >> 1) & 3u; }
            if (R(A_OBJ_POINTER) != 0x09u && R(A_OBJ_POINTER) != 0x6Fu) {
                R(A_OBJ_FLAG) = (uint8_t)((R(A_OBJ_FLAG) & 0xF0u) | 0x02u);
            }
            cycles(m, 30u);
        }
        {
            unsigned sx = (unsigned)R(Z_SCREEN_X) + RD(0xD583u + x);
            unsigned sy = (unsigned)R(Z_SCREEN_Y) + RD(0xD588u + x);
            cycles(m, 2u + 3u + 4u);
            WR(0x2005, (uint8_t)sx);
            cycles(m, 2u + 3u + 4u);
            WR(0x2005, (uint8_t)sy);
            m->carry = (uint8_t)(sy >> 8);             /* its ADC's carry: the sound's, when it returns at once */
        }
        R(Z_PPU_MASK) = (uint8_t)(R(Z_PPU_MASK) | 0x1Eu);
        cycles(m, 3u + 2u + 3u + 4u);
        WR(0x2001, R(Z_PPU_MASK));
        R(Z_PPU_CTRL) = (uint8_t)(ctrl | 0x80u);
        cycles(m, 4u + 2u + 3u + 4u);
        WR(0x2000, R(Z_PPU_CTRL));
        R(Z_SCREEN_X) = scx;
        R(Z_SCREEN) = scr;
        R(Z_NMI_WAIT) = 1u;
        ++R(Z_NMI_FRAME);
        cycles(m, 20u);
    }
    mm1l_nmi_sound(m);
    m->in_nmi = 0;
}

/* ---- the frames ----------------------------------------------------------------- */

void mm1l_machine_render(const Mm1lMachine *m, uint8_t *out_rgba)
{
    static Mm3VideoLine lines[240];
    Mm3VideoRegs r = m->frame_regs;
    mm3_video_frame(&r, m->writes, m->nwrites, lines);
    mm3_video_render_ex(m->ciram, m->palette, &m->rom, lines, m->oam, m->spill.shown, m->spill.shown_n,
                        mm3_video_nolimit, out_rgba);
}

static void snapshot(Mm1lMachine *m)
{
    m->pads = m->io.frame != NULL ? m->io.frame(m->io.user, m) : 0u;
    m->frame_regs = m->regs;
    m->nwrites = 0u;
}

/* The frame ends (the port's picture, the pads) and the NMI comes. */
static void end_frame(Mm1lMachine *m)
{
    snapshot(m);
    m->nmi_seen = 1;
    ++m->frame;
    nmi(m);
    m->line = LINE_THREAD;
    m->dot = 0u;
}

/* A vblank with NMIs off: the frame ends, nothing runs. */
static void end_frame_no_nmi(Mm1lMachine *m)
{
    snapshot(m);
    ++m->frame;
    m->line = LINE_THREAD;
    m->dot = 0u;
}

void mm1l_sync(Mm1lMachine *m)
{
    while (m->ev_i < m->nevents && !m->stop) {
        const Mm1lEvent *e = &m->events[m->ev_i];
        if (e->kind == MM1L_EV_LAG) { return; }        /* (taken by _nmi_wait) */
        if (e->frame > m->frame || (e->frame == m->frame && e->count > m->nppu)) { return; }
        if (e->frame < m->frame || e->count < m->nppu) {   /* passed by: the port is not where the ROM was */
            mm1l_fault(m, 0xFF0000u | (e->frame & 0xFFFFu));
            return;
        }
        ++m->ev_i;
        if (e->kind == MM1L_EV_VBLANK) { end_frame_no_nmi(m); } else { end_frame(m); }
    }
}

/* 7:D58D _joy: both pads, 8 reads each (the expansion port's bit ORed in:
 * none), pad 2 first; $18 is left the last read (it is written over). */
static void joy(Mm1lMachine *m)
{
    R(Z_JOY1) = (uint8_t)(m->pads & 0xFFu);
    R(Z_JOY2) = (uint8_t)(m->pads >> 8);
    R(Z_JOY1_BITS) = (uint8_t)(0x40u | (m->pads >> 7 & 1u));
}

/* 7:C01B _nmi_wait: last frame's pads kept, $1F = 0, the NMI awaited; then
 * the pads read (or forced: $68/$69; none while $95, the water's delay) and
 * the newly pressed ones. */
/* A lag NMI due (the main code at work: the ROM's $0D and carry at it)
 * taken here: at _nmi_wait, or earlier at a lag place (mm1l_lag_place). */
static void take_lags(Mm1lMachine *m, int place)       /* place: 1 the stage loop's, 2+x before object x, 0 the wait */
{
    while (!m->stop && m->ev_i < m->nevents && m->events[m->ev_i].kind == MM1L_EV_LAG &&
           m->events[m->ev_i].frame <= m->frame &&
           (place == 0 || (place == 1 && !m->events[m->ev_i].at_wait) ||
            (place >= 2 && m->events[m->ev_i].obj == (uint8_t)(place - 2)))) {
        const Mm1lEvent *e = &m->events[m->ev_i++];
        if (e->frame < m->frame) { mm1l_fault(m, 0xFE0000u | (e->frame & 0xFFFFu)); return; }
        m->lag_override = 1;                           /* a lag NMI: the main code was at work */
        m->lag_0d = e->d0d;
        m->lag_carry = e->carry;
        end_frame(m);
        m->lag_override = 0;
    }
}

uint8_t mm1l_pread(Mm1lMachine *m, uint16_t addr, uint32_t site)
{
    uint8_t v = mm1l_rd(m, addr);                      /* (its side effects: the read buffer, v) */
    long cy;
    if (m->host && m->preads == NULL) { return v; }   /* (the host's: the model's own value) */
    if (m->preads_i >= m->npreads) {
        mm1l_fault(m, site);
        return v;
    }
    cy = m->pcyc != NULL ? m->pcyc[m->preads_i] : -1;
    v = m->preads[m->preads_i++];
    if (addr >= 0x2000u && addr < 0x4000u && (addr & 7u) == 7u && cy >= 0 &&
        m->nwrites < MM1L_MAX_VIDEO_WRITES) {          /* the picture: v stepped at the read's dot */
        long pos = cy * 3L;
        Mm3VideoWrite *w = &m->writes[m->nwrites++];
        w->line = (int16_t)(pos / 341L - 21L);
        w->dot = (uint16_t)(pos % 341L);
        w->addr = 0x2008u;
        w->val = (uint8_t)(w->line >= -1 && w->line < 240);
        w->thread = 1u;
    }
    return v;
}

void mm1l_lag_place(Mm1lMachine *m)
{
    take_lags(m, 1);
}

void mm1l_lag_object(Mm1lMachine *m, uint8_t x)
{
    take_lags(m, 2 + (int)x);
}

void mm1l_nmi_wait(Mm1lMachine *m)
{
    uint8_t a;
    if (m->stop) { return; }
    take_lags(m, 0);
    if (m->stop) { return; }
    if (R(Z_WATER_DELAY) == 0u) {
        R(Z_JOY1_FRAME) = R(Z_JOY1);
        R(Z_JOY2_FRAME) = R(Z_JOY2);
    }
    R(Z_NMI_WAIT) = 0u;
    mm1l_sync(m);
    if (m->stop) { return; }
    if (!(m->regs.ctrl & 0x80u)) { mm1l_fault(m, 0x07C02Bu); return; }   /* NMIs off: the ROM would hang */
    end_frame(m);
    if (R(Z_FORCE_FLAG) != 0u) {
        a = R(Z_FORCE_BITS);
        R(Z_JOY1) = a;
    } else {
        if (R(Z_WATER_DELAY) != 0u) { return; }
        joy(m);
        a = R(Z_JOY1);
    }
    R(Z_JOY1_BITS) = (uint8_t)((a ^ R(Z_JOY1_FRAME)) & R(Z_JOY1));
    R(Z_JOY2_BITS) = (uint8_t)((R(Z_JOY2) ^ R(Z_JOY2_FRAME)) & R(Z_JOY2));
}

void mm1l_timer(Mm1lMachine *m, uint8_t a)
{
    R(Z_TIMER) = a;
    do {
        mm1l_nmi_wait(m);
        if (m->stop) { return; }
    } while (--R(Z_TIMER) != 0u);
}

/* ---- the fixed bank's helpers ------------------------------------------------------ */

void mm1l_bankswitch(Mm1lMachine *m, uint8_t b)
{
    R(Z_BANK) = b;
    WR(0xC000u + b, b);
}

/* 7:C39C _bankswitch_stage: the stage's bank (Wily's stages 6-9: 0-3). */
void mm1l_bankswitch_stage(Mm1lMachine *m)
{
    uint8_t x = R(Z_STAGE);
    if (x >= 6u) { x = (uint8_t)(x - 6u); }
    mm1l_bankswitch(m, x);
}

void mm1l_bankswitch_05(Mm1lMachine *m)
{
    mm1l_bankswitch(m, 5u);
}

void mm1l_track_queue(Mm1lMachine *m, uint8_t a)
{
    uint8_t x = R(Z_QUEUE_PTR);
    if (x == 0x10u) { return; }
    R(A_TRACK_QUEUE + x) = a;
    ++R(Z_QUEUE_PTR);
}

void mm1l_init_sprites(Mm1lMachine *m, uint8_t y, uint8_t x)
{
    do {
        R(A_OAM + y) = 0xF8u;
        y = (uint8_t)(y + 4u);
    } while (--x != 0u);
}

static void update_palette_common(Mm1lMachine *m, uint8_t a)
{
    R(Z_PAL_TYPE) = a;
    R(Z_PAL_FLAG) = 1u;
}

void mm1l_update_object_palette(Mm1lMachine *m)
{
    R(Z_PAL_ALT + 1u) = (uint8_t)(A_OBJ_PAL >> 8);
    R(Z_PAL_ORIG + 1u) = (uint8_t)(A_OBJ_PAL >> 8);
    R(Z_PAL_ALT) = (uint8_t)(A_OBJ_PAL & 0xFFu);
    R(Z_PAL_ORIG) = (uint8_t)(A_OBJ_PAL & 0xFFu);
    update_palette_common(m, 0x18u);
}

void mm1l_update_background_palette(Mm1lMachine *m)
{
    R(Z_PAL_ALT + 1u) = (uint8_t)(A_BG_PAL >> 8);
    R(Z_PAL_ORIG + 1u) = (uint8_t)(A_BG_PAL >> 8);
    R(Z_PAL_ALT) = (uint8_t)(A_BG_PAL & 0xFFu);
    R(Z_PAL_ORIG) = (uint8_t)(A_BG_PAL & 0xFFu);
    update_palette_common(m, 0x10u);
}

void mm1l_update_background_palette_alternative(Mm1lMachine *m)
{
    mm1l_update_background_palette(m);
    R(Z_PAL_ALT + 1u) = (uint8_t)(A_BG_PAL_ALT >> 8);
    R(Z_PAL_ALT) = (uint8_t)(A_BG_PAL_ALT & 0xFFu);
}

/* 7:C7AE _tiles_address: A's bits 2-7 the page in $8000-$BFFF ($04/$05),
 * bits 0-1 the bank switched in ($42 too). */
void mm1l_tiles_address(Mm1lMachine *m, uint8_t a)
{
    R(0x05) = (uint8_t)(((a & 0xFCu) >> 2) | 0x80u);
    R(0x04) = 0u;
    mm1l_bankswitch(m, (uint8_t)(a & 3u));
}

/* 7:C75B _tiles_init: the stage's CHR-RAM from its list (bank 0-5's
 * $8D00 regular stages, $8D20 Wily's: a count, then page/bank and pages
 * pairs), all of it to $0000 on. */
void mm1l_tiles_init(Mm1lMachine *m)
{
    uint16_t list = R(Z_STAGE) >= 6u ? 0x8D20u : 0x8D00u;
    mm1l_bankswitch_stage(m);
    R(0x0C) = RD(list);
    WR(0x2006, 0u);
    WR(0x2006, 0u);
    R(0x0D) = 0u;
    do {
        uint8_t a, x;
        mm1l_bankswitch_stage(m);
        a = RD(list + 1u + R(0x0D));
        x = RD(list + 2u + R(0x0D));
        mm1l_tiles_address(m, a);
        do {
            unsigned y;
            for (y = 0u; y < 256u; ++y) {
                WR(0x2007, RD((uint16_t)((R(0x04) | R(0x05) << 8) + y)));
                if (m->stop) { return; }
            }
            ++R(0x05);
        } while (--x != 0u);
        R(0x0D) = (uint8_t)(R(0x0D) + 2u);
    } while (--R(0x0C) != 0u);
    mm1l_bankswitch_05(m);
}

/* 7:C483 _init_stage_palette_special_blockset: the stage's palette
 * ($8CA0, Wily's $8CD0: 32 bytes to the PPU, 48 to $03D0) and its special
 * blocks ($8E00 / $8EA0: a count, six bytes each, to $0720). */
void mm1l_init_stage_palette_special_blockset(Mm1lMachine *m)
{
    int y;
    uint16_t sb;
    uint8_t n;
    mm1l_bankswitch_stage(m);
    if (R(Z_STAGE) >= 6u) {
        R(Z_PAL_ADDR) = 0xD0u;
        R(Z_PAL_ADDR + 1u) = 0x8Cu;
    } else {
        R(Z_PAL_ADDR) = 0xA0u;
        R(Z_PAL_ADDR + 1u) = 0x8Cu;
    }
    mm1l_palette_update_do(m, 0x20u);
    for (y = 0x2F; y >= 0; --y) {
        R(A_BG_PAL + (unsigned)y) = RD((uint16_t)((R(Z_PAL_ADDR) | R(Z_PAL_ADDR + 1u) << 8) + (unsigned)y));
    }
    sb = R(Z_STAGE) >= 6u ? (uint16_t)(0x8EA0u - 1u) : (uint16_t)(0x8E00u - 1u);
    R(0x04) = (uint8_t)(sb & 0xFFu);
    R(0x05) = (uint8_t)(sb >> 8);
    n = (uint8_t)(RD(sb + 1u) << 1);
    R(A_SPECIAL_BLOCKSETS) = n;
    {
        uint8_t y2 = (uint8_t)((uint8_t)(n << 1) + n + 1u);
        do {
            R(A_SPECIAL_BLOCKSETS - 1u + y2) = RD(sb + y2);
        } while (--y2 != 0u);
    }
    mm1l_bankswitch_05(m);
}

/* ---- reset (7:C008) ---------------------------------------------------------------- */

void mm1l_event(Mm1lMachine *m, int ev, int arg)
{
    if (m->on_event != NULL) { m->on_event(m->event_user, ev, arg); }
}

void mm1l_mega_leave(Mm1lMachine *m, int result)
{
    m->mega_result = result;
    m->stop = 1;
    if (m->exit_jmp != NULL) { longjmp(*(jmp_buf *)m->exit_jmp, 1); }
}

static uint8_t *prg_at(uint8_t *prg, int bank, unsigned cpu)
{
    return &prg[(unsigned)bank * 0x4000u + cpu - (bank == 7 ? 0xC000u : 0x8000u)];
}

void mm1l_prg_start_seg(uint8_t *prg, int stage, int want, int into, int y)
{
    int sbank = stage < 6 ? stage : stage - 6, seg = 0;
    unsigned page = 0u, count, seg_page, sets, idx = 0u;
    while (seg < want) { page += (unsigned)(*prg_at(prg, sbank, 0x8C71u + (unsigned)seg) % 32u) + 1u; ++seg; }
    count = *prg_at(prg, sbank, 0x8C71u + (unsigned)seg) % 32u;
    seg_page = page;
    page += (unsigned)into;
    count -= (unsigned)into;
    sets = *prg_at(prg, 6, 0xA452u + (unsigned)stage * 2u) + 256u * *prg_at(prg, 6, 0xA453u + (unsigned)stage * 2u);
    while (*prg_at(prg, 6, sets + idx * 4u) < page) { ++idx; }
    idx = idx == 0u ? 0xFFu : idx - 1u;
    *prg_at(prg, 7, 0xC2EBu + 12u + (unsigned)stage) = (uint8_t)page;
    *prg_at(prg, 7, 0xC51Au + 12u + (unsigned)stage) = (uint8_t)y;
    *prg_at(prg, 5, 0x93A0u + 12u + (unsigned)stage) = (uint8_t)seg;
    *prg_at(prg, 5, 0x93C3u + 12u + (unsigned)stage) = (uint8_t)idx;
    *prg_at(prg, 5, 0x93FAu + (unsigned)stage) = (uint8_t)seg_page;
    *prg_at(prg, 5, 0x9412u + (unsigned)stage) = (uint8_t)((page + count) % 256u);
}

int mm1l_boss_segment(const uint8_t *prg, int stage)
{
    int sbank = stage < 6 ? stage : stage - 6;
    int seg = prg[5u * 0x4000u + 0x13A0u + (unsigned)stage], n;
    for (n = 0; n < 40; ++n, ++seg) {
        if ((prg[(unsigned)sbank * 0x4000u + 0x0C71u + (unsigned)seg] & 0xE0u) == 0u) { break; }
    }
    return seg;
}

void mm1l_machine_reset(Mm1lMachine *m, const uint8_t *prg, const Mm1lIo *io)
{
    unsigned i;
    memset(m, 0, sizeof *m);
    m->prg = prg;
    m->io = *io;
    m->knob_stage = -1;                                /* (the knobs off) */
    m->knob_boss_hp = -1;
    m->knob_got = -1;
    m->mega_pick = -1;
    m->first_stage = -1;
    /* CHR-RAM's power-on contents are undefined; fceux fills it 00 x 4,
     * FF x 4 (as mm4_machine.c's), and the parity runs hold the port to it. */
    for (i = 0u; i < sizeof m->chr; ++i) { m->chr[i] = (uint8_t)((i & 4u) ? 0xFFu : 0x00u); }
    m->rom.prg = prg;
    m->rom.chr = m->chr;
    m->rom.prg_banks = 16u;
    m->rom.chr_mask = 7u;
    m->rom.chr_ram = 1u;
    m->rom.game = 1u;
    mm3_mmc3_init_rom(&m->regs.mapper, &m->rom);
    m->regs.mapper.r[0] = 0u;                          /* the 8 KB identity-mapped for mm3_video */
    m->regs.mapper.r[1] = 2u;
    m->regs.mapper.r[2] = 4u;
    m->regs.mapper.r[3] = 5u;
    m->regs.mapper.r[4] = 6u;
    m->regs.mapper.r[5] = 7u;
    m->line = LINE_THREAD;
    mm1l_audio_reset();
}
