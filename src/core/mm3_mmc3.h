/* mm3_mmc3.h -- Mega Man 3's cartridge (MMC3, iNES mapper 4) as the host
 * sees it (docs/MM3_PORT_PLAN.md, N0).
 *
 * MM3 runs on MMC3: 8 KB PRG banks, CHR-ROM switched in 2 KB and 1 KB banks,
 * mirroring set by the game per room, and a scanline counter IRQ that the
 * game uses for raster splits.  The lifted MM3 engine writes the mapper's
 * registers as MM3 does ($8000-$FFFF); this module keeps their state and
 * answers the host's questions: which PRG bank a CPU address reads, which
 * 8 KB of CHR the PPU sees, which mirroring.  Split frames are drawn by
 * mm3_video.h from the writes' timing.
 *
 * Nothing of MM3's is here: the ROM is the player's mm3.nes, passed in.
 */
#ifndef MM3_MMC3_H
#define MM3_MMC3_H

#include <stddef.h>
#include <stdint.h>

#define MM3_PRG_BANKS    32u          /* 8 KB each */
#define MM3_PRG_SIZE     0x40000u
#define MM3_CHR_SIZE     0x20000u     /* 128 x 1 KB */
/* CRC-32 of mm3.nes after the header (PRG then CHR), US "Megaman III (U)
 * [!]", SHA1 53197445... */
#define MM3_BODY_CRC32   0x603AAA57u

typedef struct {
    const uint8_t *prg;               /* MM3_PRG_SIZE (MM3), prg_banks x 8 KB (the others) */
    const uint8_t *chr;               /* MM3_CHR_SIZE, or the machine's 8 KB of CHR-RAM */
    /* The cartridge's shape; 0 = MM3's (32 PRG banks, CHR mask $7F).  MM4-MM6
     * run on the same MMC3 model (docs/MM456_PORT_PLAN.md, section 2). */
    uint8_t        prg_banks;         /* 8 KB banks */
    uint8_t        chr_mask;          /* 1 KB CHR bank mask: $7F MM3, $FF MM5, $07 CHR-RAM */
    uint8_t        chr_ram;           /* 1: chr is RAM the game writes through $2007 */
    uint8_t        game;              /* 3-6 */
} Mm3Rom;

/* The other MMC3 Mega Mans: iNES checks and CRC-32s of PRG+CHR. */
#define MM4_BODY_CRC32   0x18A2E74Fu  /* 64 x 8 KB PRG, CHR-RAM */
#define MM5_BODY_CRC32   0x3EDCF7E8u  /* 32 x 8 KB PRG, 256 KB CHR-ROM */
#define MM6_BODY_CRC32   0x988798A8u  /* 64 x 8 KB PRG, CHR-RAM */

/* Checks an iNES image is MM3 (mapper 4, 16 x 16 KB PRG, 16 x 8 KB CHR, the
 * CRC) and points `rom` into it.  Returns 0, or -1 with a reason in err. */
int mm3_rom_bind(Mm3Rom *rom, const uint8_t *ines, size_t len, char *err, size_t err_len);

/* The same for Mega Man `game` (3-6).  A CHR-RAM game's rom->chr is left
 * NULL: the machine points it at its own CHR-RAM. */
int mm3_rom_bind_game(Mm3Rom *rom, int game, const uint8_t *ines, size_t len, char *err, size_t err_len);

/* Which of MM3-MM6 an iNES image is (by CRC), or 0. */
int mm3_rom_which_game(const uint8_t *ines, size_t len);

/* The CRC checks above also pass a body this says is the game (a host sets
 * it: the SDL build, to port_rom_body_ok -- a copy the ROM locator rebuilt
 * into the reference layout).  NULL: the CRC alone. */
extern int (*mm3_rom_accept)(int game, const uint8_t *body, size_t n);

typedef struct {
    uint8_t bank_select;              /* $8000: bits 0-2 register, 6 PRG mode, 7 CHR A12 inversion */
    uint8_t r[8];                     /* R0-R5 CHR, R6-R7 PRG */
    uint8_t mirroring;                /* $A000 bit 0: 0 vertical, 1 horizontal */
    uint8_t ram_protect;              /* $A001 */
    uint8_t irq_latch;                /* $C000 */
    uint8_t irq_reload;               /* $C001 written: reload on the next clock */
    uint8_t irq_enabled;              /* $E001 enables, $E000 disables (and acknowledges) */
    uint8_t irq_counter;
    uint8_t prg_banks;                /* the cartridge's (Mm3Rom); 0 = MM3's 32 */
    uint8_t chr_mask;                 /* the cartridge's; 0 = MM3's $7F */
} Mm3Mmc3;

/* Power-on: all zero, as the game's reset assumes nothing either. */
void mm3_mmc3_init(Mm3Mmc3 *m);

/* Power-on for a cartridge of rom's shape. */
void mm3_mmc3_init_rom(Mm3Mmc3 *m, const Mm3Rom *rom);

/* A CPU write to $8000-$FFFF. */
void mm3_mmc3_write(Mm3Mmc3 *m, uint16_t addr, uint8_t v);

/* The 8 KB PRG bank a CPU address in $8000-$FFFF reads. */
unsigned mm3_mmc3_prg_bank(const Mm3Mmc3 *m, uint16_t addr);

/* A CPU read of $8000-$FFFF. */
uint8_t mm3_mmc3_read(const Mm3Mmc3 *m, const Mm3Rom *rom, uint16_t addr);

/* The 1 KB CHR bank the PPU sees at pattern address slot*1KB (slot 0-7). */
unsigned mm3_mmc3_chr_bank(const Mm3Mmc3 *m, unsigned slot);

/* The PPU's $0000-$1FFF as the CHR registers map it. */
void mm3_mmc3_chr_view(const Mm3Mmc3 *m, const Mm3Rom *rom, uint8_t out[0x2000]);

/* MM2PPUState.nt_mirror for the current mirroring (2 vertical, 3 horizontal). */
uint8_t mm3_mmc3_nt_mirror(const Mm3Mmc3 *m);

/* One scanline clock of the IRQ counter (the PPU's A12 rise, once per
 * rendered line).  Returns 1 if the IRQ fires on this line. */
int mm3_mmc3_clock(Mm3Mmc3 *m);

#endif /* MM3_MMC3_H */
