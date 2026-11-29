/* port_rom_id.c -- see port_rom_id.h. */
#include "port_rom_id.h"
#include "core/mm3_mmc3.h"         /* MM4/5/6_BODY_CRC32 */
#include "core/port_rom_locate.h"

#include <stdio.h>
#include <string.h>

/* The CRCs are the ones each game's loader already checks (sdl_main.c's
 * MM1_PRG_CRC32, mm3_mmc3.h's MM3..MM6 body CRCs) plus Mega Man II's PRG as
 * the four dumps the web page has always listed carry it (the reference and
 * its NES 2.0-header copy share one PRG). */
const PortRomKnown port_rom_known[] = {
    { 1u,  2, 8u,  0u,  PORT_ROM_BODY_PRG,     0x6EE4BB0Au,     "MEGA MAN (USA)" },
    { 2u, -1, 16u, 0u,  PORT_ROM_BODY_PRG,     0x0FCFC04Du,     "MEGA MAN II (USA)" },
    { 2u, -1, 16u, 0u,  PORT_ROM_BODY_PRG,     0xCF5DE2BCu,     "MEGA MAN II (USA VARIANT)" },
    { 2u, -1, 16u, 0u,  PORT_ROM_BODY_PRG,     0x834FD572u,     "MEGA MAN II (USA VARIANT)" },
    { 2u, -1, 16u, 0u,  PORT_ROM_BODY_PRG,     0x891C14BCu,     "MEGA MAN II (USA VARIANT)" },
    { 3u,  4, 16u, 16u, PORT_ROM_BODY_PRG_CHR, MM3_BODY_CRC32,  "MEGA MAN III (USA)" },
    { 4u,  4, 32u, 0u,  PORT_ROM_BODY_PRG_CHR, MM4_BODY_CRC32,  "MEGA MAN IV (USA)" },
    { 5u,  4, 16u, 32u, PORT_ROM_BODY_PRG_CHR, MM5_BODY_CRC32,  "MEGA MAN V (USA)" },
    { 6u,  4, 32u, 0u,  PORT_ROM_BODY_PRG_CHR, MM6_BODY_CRC32,  "MEGA MAN VI (USA)" },
};
const size_t port_rom_known_count = sizeof port_rom_known / sizeof port_rom_known[0];

/* Mega Man II's shape, unverified: its CAPCOM credit (the boot font's
 * letters, ASCII + $80) at this PRG offset in every US dump. */
#define MM2_SIG_OFFSET 0x36E9Eu
static const uint8_t k_mm2_sig[6] = { 0xC3u, 0xC1u, 0xD0u, 0xC3u, 0xCFu, 0xCDu };

uint32_t port_rom_crc32(const uint8_t *p, size_t n)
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

static const char *const k_names[PORT_ROM_GAMES + 1] = {
    "", "MEGA MAN", "MEGA MAN II", "MEGA MAN III", "MEGA MAN IV", "MEGA MAN V", "MEGA MAN VI"
};
static const char *const k_files[PORT_ROM_GAMES + 1] = {
    "", "mm1.nes", "mm2.nes", "mm3.nes", "mm4.nes", "mm5.nes", "mm6.nes"
};

const char *port_rom_game_name(int game)
{
    return (game >= 1 && game <= PORT_ROM_GAMES) ? k_names[game] : "";
}

const char *port_rom_file_name(int game)
{
    return (game >= 1 && game <= PORT_ROM_GAMES) ? k_files[game] : "";
}

/* The body a table entry's CRC covers, or NULL when the file is too short. */
static const uint8_t *entry_body(const PortRomKnown *k, const uint8_t *ines, size_t len,
                                 size_t *n)
{
    size_t off = 16u, need;
    if (k->body == PORT_ROM_BODY_PRG) {
        off += (ines[6] & 0x04u) ? 512u : 0u;
        need = (size_t)k->prg16 * 0x4000u;
    } else {
        need = (size_t)k->prg16 * 0x4000u + (size_t)k->chr8 * 0x2000u;
    }
    if (len < off || len - off < need) { return NULL; }
    *n = need;
    return ines + off;
}

PortRomId port_rom_identify_in(const uint8_t *ines, size_t len,
                               const PortRomKnown *table, size_t count)
{
    static char     looks[80];
    PortRomId       r;
    unsigned        mapper;
    size_t          i;
    int             shape_game = 0, shape_other = 0;

    r.game = 0u;
    r.verified = 0u;
    r.what = "NOT AN NES ROM";
    if (ines == NULL || len < 16u || memcmp(ines, "NES\x1A", 4) != 0) { return r; }
    mapper = (unsigned)(ines[6] >> 4) | (unsigned)(ines[7] & 0xF0u);

    for (i = 0u; i < count; ++i) {
        const PortRomKnown *k = &table[i];
        const uint8_t *body;
        size_t n = 0u;
        if (ines[4] != k->prg16 || ines[5] != k->chr8) { continue; }
        if (k->mapper >= 0 && (unsigned)k->mapper != mapper) { continue; }
        if (shape_game == 0) { shape_game = k->game; }
        else if (shape_game != k->game && shape_other == 0) { shape_other = k->game; }
        body = entry_body(k, ines, len, &n);
        if (body != NULL && port_rom_crc32(body, n) == k->crc) {
            r.game = k->game;
            r.verified = 1u;
            r.what = k->name;
            return r;
        }
    }

    /* Mega Man II by its shape and credit: a dump not in the table. */
    if (mapper == 1u && ines[4] == 16u && ines[5] == 0u) {
        size_t off = 16u + ((ines[6] & 0x04u) ? 512u : 0u);
        if (len >= off + 16u * 0x4000u &&
            memcmp(ines + off + MM2_SIG_OFFSET, k_mm2_sig, sizeof k_mm2_sig) == 0) {
            r.game = 2u;
            r.what = "MEGA MAN II (UNVERIFIED DUMP)";
            return r;
        }
    }

    if (shape_game != 0) {
        if (shape_other != 0) {
            int lo = shape_game < shape_other ? shape_game : shape_other;
            int hi = shape_game < shape_other ? shape_other : shape_game;
            /* "MEGA MAN IV OR VI": the second name without its "MEGA MAN " */
            snprintf(looks, sizeof looks, "UNKNOWN DUMP - IF IT IS %s OR %s, USE THE USA ONE",
                     port_rom_game_name(lo), port_rom_game_name(hi) + 9);
        } else {
            snprintf(looks, sizeof looks, "UNKNOWN DUMP - IF IT IS %s, USE THE USA ONE",
                     port_rom_game_name(shape_game));
        }
        r.what = looks;
        return r;
    }
    r.what = "NOT A MEGA MAN ROM THIS PORT KNOWS";
    return r;
}

int port_rom_identify_known(const uint8_t *ines, size_t len)
{
    PortRomId r = port_rom_identify_in(ines, len, port_rom_known, port_rom_known_count);
    return r.verified != 0u;
}

PortRomId port_rom_identify(const uint8_t *ines, size_t len)
{
    static char   what[96];
    PortRomId     r = port_rom_identify_in(ines, len, port_rom_known, port_rom_known_count);
    PortRomLocate l;
    if (r.verified) { return r; }
    l = port_rom_locate(ines, len);
    if (l.game == 0u) { return r; }
    if (port_rom_locate_ok(&l)) {
        r.game = l.game;
        r.verified = l.exact;
        if (l.exact) {
            snprintf(what, sizeof what, "%s (USA) - REARRANGED COPY", port_rom_game_name(l.game));
        } else {
            snprintf(what, sizeof what, "%s - CLOSE MATCH, %u%% FOUND", port_rom_game_name(l.game),
                     (unsigned)((uint64_t)l.found * 100u / l.blocks));
        }
        r.what = what;
        return r;
    }
    /* Some of a game, too little to run: say which, unless the old checks
     * (Mega Man II's credit) took it. */
    if (r.game == 0u && (uint64_t)l.found * 4u >= l.blocks) {
        snprintf(what, sizeof what, "LOOKS LIKE %s BUT ONLY %u%% OF IT IS THERE",
                 port_rom_game_name(l.game), (unsigned)((uint64_t)l.found * 100u / l.blocks));
        r.what = what;
    }
    return r;
}
