/* mm3_mmc3.c -- MMC3 (mapper 4) for Mega Man 3.  See mm3_mmc3.h. */
#include "core/mm3_mmc3.h"

#include <stdio.h>
#include <string.h>

static uint32_t mm3_crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    size_t   i;
    int      k;
    for (i = 0u; i < n; ++i) {
        c ^= p[i];
        for (k = 0; k < 8; ++k) { c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    }
    return ~c;
}

int (*mm3_rom_accept)(int game, const uint8_t *body, size_t n);

static int body_ok(int game, const uint8_t *body, size_t n, uint32_t want)
{
    return mm3_crc32(body, n) == want || (mm3_rom_accept != NULL && mm3_rom_accept(game, body, n));
}

int mm3_rom_bind(Mm3Rom *rom, const uint8_t *ines, size_t len, char *err, size_t err_len)
{
    unsigned mapper;
    uint32_t crc;

    if (len < 16u + MM3_PRG_SIZE + MM3_CHR_SIZE || memcmp(ines, "NES\x1A", 4) != 0) {
        snprintf(err, err_len, "not an iNES image of MM3's size");
        return -1;
    }
    mapper = (unsigned)(ines[6] >> 4) | (unsigned)(ines[7] & 0xF0u);
    if (mapper != 4u || ines[4] != 16u || ines[5] != 16u) {
        snprintf(err, err_len, "mapper %u, %u x 16 KB PRG, %u x 8 KB CHR (MM3 is mapper 4, 16, 16)",
                 mapper, (unsigned)ines[4], (unsigned)ines[5]);
        return -1;
    }
    crc = mm3_crc32(ines + 16, MM3_PRG_SIZE + MM3_CHR_SIZE);
    if (crc != MM3_BODY_CRC32 && !body_ok(3, ines + 16, MM3_PRG_SIZE + MM3_CHR_SIZE, MM3_BODY_CRC32)) {
        snprintf(err, err_len, "not Mega Man III (U) [!] (CRC32 %08X, expected %08X)",
                 (unsigned)crc, (unsigned)MM3_BODY_CRC32);
        return -1;
    }
    memset(rom, 0, sizeof *rom);
    rom->prg = ines + 16;
    rom->chr = ines + 16 + MM3_PRG_SIZE;
    rom->game = 3u;
    return 0;
}

static const struct {
    uint8_t prg16, chr8;              /* iNES units */
    uint32_t crc;
    const char *name;
} k_games[7] = {
    [3] = { 16u, 16u, MM3_BODY_CRC32, "Megaman III (U) [!]" },
    [4] = { 32u, 0u,  MM4_BODY_CRC32, "Mega Man 4 (U)" },
    [5] = { 16u, 32u, MM5_BODY_CRC32, "Mega Man 5 (U)" },
    [6] = { 32u, 0u,  MM6_BODY_CRC32, "Mega Man 6 (U)" },
};

int mm3_rom_bind_game(Mm3Rom *rom, int game, const uint8_t *ines, size_t len, char *err, size_t err_len)
{
    size_t prg, chr;
    unsigned mapper;
    uint32_t crc;
    if (game == 3) { return mm3_rom_bind(rom, ines, len, err, err_len); }
    if (game < 4 || game > 6) {
        snprintf(err, err_len, "no Mega Man %d cartridge", game);
        return -1;
    }
    prg = (size_t)k_games[game].prg16 * 0x4000u;
    chr = (size_t)k_games[game].chr8 * 0x2000u;
    if (len < 16u + prg + chr || memcmp(ines, "NES\x1A", 4) != 0) {
        snprintf(err, err_len, "not an iNES image of MM%d's size", game);
        return -1;
    }
    mapper = (unsigned)(ines[6] >> 4) | (unsigned)(ines[7] & 0xF0u);
    if (mapper != 4u || ines[4] != k_games[game].prg16 || ines[5] != k_games[game].chr8) {
        snprintf(err, err_len, "mapper %u, %u x 16 KB PRG, %u x 8 KB CHR (MM%d is mapper 4, %u, %u)",
                 mapper, (unsigned)ines[4], (unsigned)ines[5], game,
                 (unsigned)k_games[game].prg16, (unsigned)k_games[game].chr8);
        return -1;
    }
    crc = mm3_crc32(ines + 16, prg + chr);
    if (crc != k_games[game].crc && !body_ok(game, ines + 16, prg + chr, k_games[game].crc)) {
        snprintf(err, err_len, "not %s (CRC32 %08X, expected %08X)", k_games[game].name,
                 (unsigned)crc, (unsigned)k_games[game].crc);
        return -1;
    }
    memset(rom, 0, sizeof *rom);
    rom->prg = ines + 16;
    rom->chr = chr ? ines + 16 + prg : NULL;
    rom->prg_banks = (uint8_t)(prg / 0x2000u);
    rom->chr_mask = (uint8_t)(chr ? chr / 0x400u - 1u : 7u);
    rom->chr_ram = (uint8_t)(chr == 0u);
    rom->game = (uint8_t)game;
    return 0;
}

int mm3_rom_which_game(const uint8_t *ines, size_t len)
{
    int g;
    if (len < 16u || memcmp(ines, "NES\x1A", 4) != 0) { return 0; }
    for (g = 3; g <= 6; ++g) {
        size_t body = (size_t)k_games[g].prg16 * 0x4000u + (size_t)k_games[g].chr8 * 0x2000u;
        if (ines[4] == k_games[g].prg16 && ines[5] == k_games[g].chr8 && len >= 16u + body &&
            body_ok(g, ines + 16, body, k_games[g].crc)) { return g; }
    }
    return 0;
}

void mm3_mmc3_init(Mm3Mmc3 *m)
{
    memset(m, 0, sizeof *m);
}

void mm3_mmc3_init_rom(Mm3Mmc3 *m, const Mm3Rom *rom)
{
    memset(m, 0, sizeof *m);
    if (rom->game != 3u) {
        m->prg_banks = rom->prg_banks;
        m->chr_mask = rom->chr_mask;
    }
}

void mm3_mmc3_write(Mm3Mmc3 *m, uint16_t addr, uint8_t v)
{
    int odd = (addr & 1u) != 0u;
    switch (addr & 0xE000u) {
    case 0x8000u:
        if (odd) { m->r[m->bank_select & 7u] = v; } else { m->bank_select = v; }
        break;
    case 0xA000u:
        if (odd) { m->ram_protect = v; } else { m->mirroring = (uint8_t)(v & 1u); }
        break;
    case 0xC000u:
        if (odd) { m->irq_counter = 0u; m->irq_reload = 1u; } else { m->irq_latch = v; }
        break;
    case 0xE000u:
        m->irq_enabled = (uint8_t)(odd ? 1u : 0u);
        break;
    default:
        break;
    }
}

unsigned mm3_mmc3_prg_bank(const Mm3Mmc3 *m, uint16_t addr)
{
    unsigned banks = m->prg_banks ? m->prg_banks : MM3_PRG_BANKS;
    unsigned last = banks - 1u, mask = banks - 1u;
    int swap = (m->bank_select & 0x40u) != 0u;   /* $8000 fixed to the second-last */
    switch (addr & 0xE000u) {
    case 0x8000u: return swap ? last - 1u : (m->r[6] & mask);
    case 0xA000u: return m->r[7] & mask;
    case 0xC000u: return swap ? (m->r[6] & mask) : last - 1u;
    default:      return last;
    }
}

uint8_t mm3_mmc3_read(const Mm3Mmc3 *m, const Mm3Rom *rom, uint16_t addr)
{
    return rom->prg[(size_t)mm3_mmc3_prg_bank(m, addr) * 0x2000u + (addr & 0x1FFFu)];
}

unsigned mm3_mmc3_chr_bank(const Mm3Mmc3 *m, unsigned slot)
{
    /* Unswapped: R0 at $0000 and R1 at $0800 (2 KB each, low bit ignored),
     * R2-R5 at $1000-$1C00.  CHR A12 inversion swaps the two halves. */
    unsigned s = (m->bank_select & 0x80u) ? (slot ^ 4u) : slot;
    unsigned b;
    if (s < 4u) {
        b = (unsigned)(m->r[s >> 1] & 0xFEu) + (s & 1u);
    } else {
        b = m->r[2u + (s - 4u)];
    }
    return b & (m->chr_mask ? m->chr_mask : 0x7Fu);
}

void mm3_mmc3_chr_view(const Mm3Mmc3 *m, const Mm3Rom *rom, uint8_t out[0x2000])
{
    unsigned slot;
    for (slot = 0u; slot < 8u; ++slot) {
        memcpy(out + slot * 0x400u, rom->chr + (size_t)mm3_mmc3_chr_bank(m, slot) * 0x400u, 0x400u);
    }
}

uint8_t mm3_mmc3_nt_mirror(const Mm3Mmc3 *m)
{
    return (uint8_t)(m->mirroring ? 3u : 2u);
}

int mm3_mmc3_clock(Mm3Mmc3 *m)
{
    if (m->irq_counter == 0u || m->irq_reload) {
        m->irq_counter = m->irq_latch;
        m->irq_reload = 0u;
    } else {
        --m->irq_counter;
    }
    return m->irq_counter == 0u && m->irq_enabled;
}
