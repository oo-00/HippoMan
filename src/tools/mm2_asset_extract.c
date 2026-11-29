/*
 * mm2_asset_extract.c — build an asset pack from the user's own ROM.
 *
 * This is the only place in the tree that is allowed to know a bank number or
 * a CPU address.  Everything downstream addresses content by type and id; see
 * include/core/mm2_asset_pack.h for why.
 *
 * Nametables are NOT copied out of the ROM: the ROM stores them as metatile
 * map streams, and we expand them here by driving the already-lifted LC96B
 * (mm2_emit_stream_lc96b) and LD120 (mm2_nmi_screen_update_ld11b) against the
 * real bank data, capturing the PPU writes.  That gives us the decoded form a
 * level editor or a replacement pack can actually produce, and it keeps one
 * implementation of the expansion rather than a second one written in a tool.
 *
 * The CLI wrapper lives in mm2_extract_assets.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/mm2_asset_pack.h"
#include "tools/mm2_asset_extract.h"
#include "core/mm2_reset_nmi.h"
#include "core/mm2_frame_loop.h"

#define PRG_BANK_SIZE 0x4000u
#define NMT_BYTES     1024u
#define NMT_TILES      960u
#define NMT_ATTRS       64u

/* ── ROM image ───────────────────────────────────────────────────────── */

typedef struct Rom {
    const uint8_t *prg;
    size_t         size;
} Rom;

/* Bank-window read.  Returns NULL when the request falls outside the ROM, so
 * a short or foreign ROM fails the extraction instead of producing garbage. */
static const uint8_t *rom_at(const Rom *rom, uint8_t bank, uint16_t cpu_addr,
                             size_t len)
{
    size_t off;
    if (cpu_addr < 0x8000u) { return NULL; }
    off = (size_t)bank * PRG_BANK_SIZE + (size_t)(cpu_addr - 0x8000u);
    if (off + len > rom->size) { return NULL; }
    return rom->prg + off;
}

/* ── nametable expansion ─────────────────────────────────────────────── */

/* A 4 KB CIRAM model.  LC96B targets $20xx or $24xx depending on bit 6 of z08,
 * so both windows are captured and the caller reads the one it filled. */
typedef struct VramCapture {
    uint8_t  vram[0x1000];
    uint16_t addr;
    int      latch;
} VramCapture;

static void vc_addr(void *user, uint8_t v)
{
    VramCapture *vc = (VramCapture *)user;
    if (vc->latch == 0) { vc->addr = (uint16_t)((uint16_t)v << 8); vc->latch = 1; }
    else                { vc->addr = (uint16_t)(vc->addr | v);     vc->latch = 0; }
}

static void vc_data(void *user, uint8_t v)
{
    VramCapture *vc = (VramCapture *)user;
    vc->vram[vc->addr & 0x0FFFu] = v;
    vc->addr = (uint16_t)(vc->addr + 1u);
}

/* One decoded 1 KB nametable: 960 tile bytes then 64 attribute bytes.
 *
 * `z08_start` is the ROM's own stream cursor.  Its bit 6 chooses the CIRAM
 * half LC96B writes into, and the low bits index the metatile map at
 * (z09 << 8) + z08.  z1a walks 0..63, each step emitting one 4x4-tile block;
 * LD120 is flushed every 4 blocks because nmi_ld11b_stream_0310 holds exactly
 * that many. */
static int expand_nametable(const Rom *rom, uint8_t bank, uint8_t z09,
                            uint8_t z08_start, uint8_t *out /* 1024 */)
{
    VramCapture       vc;
    MM2ResetNmiState  nmi;
    MM2ResetNmiIO     io;
    const uint8_t    *bank_data;
    unsigned          z1a;
    uint8_t           z08 = z08_start;
    unsigned          base;

    bank_data = rom_at(rom, bank, 0x8000u, PRG_BANK_SIZE);
    if (bank_data == NULL) { return 1; }

    memset(&vc, 0, sizeof vc);
    memset(&nmi, 0, sizeof nmi);
    memset(&io, 0, sizeof io);
    io.ppu_addr_write = vc_addr;
    io.ppu_data_write = vc_data;
    io.user           = &vc;

    for (z1a = 0u; z1a < 64u; z1a++) {
        uint16_t       cpu = (uint16_t)(((uint16_t)z09 << 8) | z08);
        const uint8_t *map = rom_at(rom, bank, cpu, 1u);
        if (map == NULL) { return 1; }

        mm2_emit_stream_lc96b(bank, z08, (uint8_t)z1a,
                              &nmi.z1b_screen_update_count,
                              map, bank_data, PRG_BANK_SIZE,
                              nmi.nmi_ld11b_stream_0310,
                              nmi.nmi_ld11b_stream_0310 + 1u,
                              nmi.nmi_ld11b_stream_0310 + 4u,
                              nmi.nmi_ld11b_stream_0310 + 5u,
                              nmi.nmi_ld11b_hdr_0300,
                              nmi.nmi_ld11b_hdr_0304,
                              nmi.nmi_ld11b_addr_0308,
                              nmi.nmi_ld11b_addr_030c,
                              nmi.nmi_ld11b_seed_0350);
        z08 = (uint8_t)(z08 + 1u);

        if (nmi.z1b_screen_update_count >= 4u) {
            mm2_nmi_screen_update_ld11b(&nmi, &io);
        }
    }
    if (nmi.z1b_screen_update_count != 0u) {
        mm2_nmi_screen_update_ld11b(&nmi, &io);
    }

    /* bit 6 of the starting cursor picks $20xx (CIRAM A) or $24xx (CIRAM B). */
    base = (z08_start & 0x40u) ? 0x0400u : 0x0000u;
    memcpy(out,             vc.vram + base,          NMT_TILES);
    memcpy(out + NMT_TILES, vc.vram + base + 0x3C0u, NMT_ATTRS);
    return 0;
}

/* LA7B0 / LA57C store the difficulty screen bottom-up: tile row k comes from
 * $B2F1 + (31 - k) * 32, and the attribute block is the 64 bytes at $B2F1
 * read backwards.  Both are rewritten here into PPU order so that a consumer
 * -- or an editor -- sees a plain top-to-bottom screen. */
static int extract_reversed_nametable(const Rom *rom, uint8_t bank,
                                      uint16_t base_addr, uint8_t *out)
{
    const uint8_t *src;
    unsigned       k, i;

    src = rom_at(rom, bank, base_addr, 32u * 32u);
    if (src == NULL) { return 1; }

    for (k = 0u; k < 30u; k++) {
        memcpy(out + k * 32u, src + (31u - k) * 32u, 32u);
    }
    for (i = 0u; i < NMT_ATTRS; i++) {
        out[NMT_TILES + i] = src[NMT_ATTRS - 1u - i];
    }
    return 0;
}

/* LA75F title sprite animation: a 16-entry split pointer table (lo bytes at
 * $AB23, hi at $AB30) into variable-length frame lists, each `count` followed
 * by count x 4 bytes.  Packed here as a 16-entry uint16 offset/length header
 * followed by the lists, so the pack carries no ROM addresses. */
static int extract_title_anim(const Rom *rom, uint8_t bank,
                              uint8_t **out_buf, size_t *out_len)
{
    const uint8_t *lo, *hi;
    uint8_t       *buf;
    size_t         cursor = 16u * 4u;   /* header: 16 x (u16 offset, u16 len) */
    size_t         cap    = cursor + 16u * 256u;
    unsigned       m;

    lo = rom_at(rom, bank, 0xAB23u, 16u);
    hi = rom_at(rom, bank, 0xAB30u, 16u);
    if (lo == NULL || hi == NULL) { return 1; }

    buf = (uint8_t *)calloc(1u, cap);
    if (buf == NULL) { return 1; }

    for (m = 0u; m < 16u; m++) {
        uint16_t       addr = (uint16_t)(((uint16_t)hi[m] << 8) | lo[m]);
        const uint8_t *entry;
        size_t         len = 0u;

        /* The ROM's own guard: only $AB..$AD hold frame lists; other pointers
         * are unused slots, stored here as zero-length. */
        if (hi[m] >= 0xABu && hi[m] <= 0xADu) {
            entry = rom_at(rom, bank, addr, 1u);
            if (entry == NULL) { free(buf); return 1; }
            len = 1u + (size_t)entry[0] * 4u;
            entry = rom_at(rom, bank, addr, len);
            if (entry == NULL || cursor + len > cap) { free(buf); return 1; }
            memcpy(buf + cursor, entry, len);
        }

        buf[m * 4u + 0u] = (uint8_t)(cursor & 0xFFu);
        buf[m * 4u + 1u] = (uint8_t)((cursor >> 8) & 0xFFu);
        buf[m * 4u + 2u] = (uint8_t)(len & 0xFFu);
        buf[m * 4u + 3u] = (uint8_t)((len >> 8) & 0xFFu);
        cursor += len;
    }

    *out_buf = buf;
    *out_len = cursor;
    return 0;
}

/* Defined below, next to the manifest it serves. */
static int add_or_fail(MM2AssetWriter *w, MM2AssetType t, uint32_t id,
                       const uint8_t *p, size_t n, const char *what);

/* The ending sequence indexes its sprite data through a split lo/hi pointer
 * table.  Convert to plain offsets from the data's base so nothing downstream
 * needs a CPU address. */
static int add_ending_sprite_offsets(const Rom *rom, MM2AssetWriter *w)
{
    const uint8_t *lo = rom_at(rom, 0x09u, 0x8700u, MM2_ENDING_SPRITE_FRAMES);
    const uint8_t *hi = rom_at(rom, 0x09u, 0x8708u, MM2_ENDING_SPRITE_FRAMES);
    uint8_t out[MM2_ENDING_SPRITE_OFF_LEN];
    unsigned i;

    if (lo == NULL || hi == NULL) { return 1; }

    for (i = 0u; i < MM2_ENDING_SPRITE_FRAMES; i++) {
        uint16_t ptr = (uint16_t)(((uint16_t)hi[i] << 8) | lo[i]);
        uint16_t off;
        if (ptr < 0x8710u) { return 1; }   /* before the data it points into */
        off = (uint16_t)(ptr - 0x8710u);
        out[i * 2u]      = (uint8_t)(off & 0xFFu);
        out[i * 2u + 1u] = (uint8_t)(off >> 8);
    }
    return add_or_fail(w, MM2_ASSET_TABLE, (uint32_t)MM2_TABLE_ENDING_SPRITE_OFF,
                       out, sizeof out, "ending sprite offsets");
}

/* ── metatile collision tables ───────────────────────────────────────────
 *
 * Derived, not copied.  Each stage bank holds a TSA table at $8000 (1 KB: four
 * bytes per metatile -- topleft, bottomleft, topright, bottomright -- whose top
 * two bits are that quadrant's collision class) and a mapset at $8500 (2816 B
 * of metatile ids, the stage's actual room layout).
 *
 * These used to be derived from a third-party disassembly's *_tsa.asm and
 * *_mapset.asm and checked in as a 4.6 KB header.  Both inputs are verbatim in
 * the ROM at fixed offsets, so the disassembly was never needed; reading them
 * here drops that dependency along with the committed tables. */

#define TSA_ADDR     0x8000u
#define TSA_LEN      1024u
#define MAPSET_ADDR  0x8500u
#define MAPSET_LEN   2816u

/* A 16x16 metatile takes the strongest class any of its four quadrants has. */
static uint8_t metatile_class(const uint8_t *tsa_entry)
{
    uint8_t strongest = 0u;
    unsigned q;

    for (q = 0u; q < 4u; q++) {
        uint8_t cls = (uint8_t)((tsa_entry[q] >> 6) & 0x03u);
        if (cls > strongest) { strongest = cls; }
    }
    return strongest;
}

/* Anything with a non-zero class in any quadrant blocks, in this coarse
 * 16x16 model. */
static uint8_t metatile_solid(const uint8_t *tsa_entry)
{
    return (uint8_t)(metatile_class(tsa_entry) != 0u);
}

static int add_metatile_tables(const Rom *rom, MM2AssetWriter *w)
{
    /* Usage tallies for the two zone-independent tables. */
    unsigned solid_uses[MM2_METATILE_TABLE_LEN];
    unsigned pass_uses[MM2_METATILE_TABLE_LEN];
    unsigned class_uses[MM2_METATILE_TABLE_LEN][4];
    uint8_t  solid[MM2_METATILE_TABLE_LEN];
    uint8_t  klass[MM2_METATILE_TABLE_LEN];
    unsigned bank, i, c;

    memset(solid_uses, 0, sizeof solid_uses);
    memset(pass_uses,  0, sizeof pass_uses);
    memset(class_uses, 0, sizeof class_uses);

    for (bank = 0u; bank < MM2_METATILE_ZONE_BANKS; bank++) {
        const uint8_t *tsa    = rom_at(rom, (uint8_t)bank, TSA_ADDR, TSA_LEN);
        const uint8_t *mapset = rom_at(rom, (uint8_t)bank, MAPSET_ADDR, MAPSET_LEN);
        if (tsa == NULL || mapset == NULL) { return 1; }

        for (i = 0u; i < MM2_METATILE_TABLE_LEN; i++) {
            solid[i] = metatile_solid(tsa + i * 4u);
            klass[i] = metatile_class(tsa + i * 4u);
        }
        if (add_or_fail(w, MM2_ASSET_TABLE,
                        (uint32_t)MM2_TABLE_METATILE_SOLID_ZONE + bank,
                        solid, sizeof solid, "metatile solid table") != 0) {
            return 1;
        }
        if (add_or_fail(w, MM2_ASSET_TABLE,
                        (uint32_t)MM2_TABLE_METATILE_CLASS_ZONE + bank,
                        klass, sizeof klass, "metatile class table") != 0) {
            return 1;
        }

        /* Weight by how often the stage actually places each metatile, so a
         * disagreement between stages is settled by the one that uses it
         * most rather than by bank order. */
        for (i = 0u; i < MAPSET_LEN; i++) {
            uint8_t id = mapset[i];
            class_uses[id][klass[id]]++;
            if (solid[id] != 0u) { solid_uses[id]++; } else { pass_uses[id]++; }
        }
    }

    for (i = 0u; i < MM2_METATILE_TABLE_LEN; i++) {
        unsigned best = 0u;
        if (solid_uses[i] == 0u && pass_uses[i] == 0u) {
            /* Placed by no stage: no evidence either way, so passable. */
            solid[i] = 0u;
            klass[i] = 0u;
            continue;
        }
        solid[i] = (uint8_t)(solid_uses[i] >= pass_uses[i]);
        for (c = 1u; c < 4u; c++) {
            if (class_uses[i][c] > class_uses[i][best]) { best = c; }
        }
        klass[i] = (uint8_t)best;
    }

    if (add_or_fail(w, MM2_ASSET_TABLE, (uint32_t)MM2_TABLE_METATILE_SOLID,
                    solid, sizeof solid, "metatile solid table") != 0) {
        return 1;
    }
    return add_or_fail(w, MM2_ASSET_TABLE, (uint32_t)MM2_TABLE_METATILE_CLASS,
                       klass, sizeof klass, "metatile class table");
}

/* ── engine parameter tables ─────────────────────────────────────────────
 * A few hundred small ROM tables the frame loop reads: animation pointers,
 * per-weapon damage, object dimensions, palettes, spawn data.  Straight
 * copies, so the manifest is generated -- see tools/gen_engine_tables.py. */
#include "tools/mm2_engine_manifest.inc"

static int add_engine_tables(const Rom *rom, MM2AssetWriter *w)
{
    unsigned i;

    for (i = 0u; i < sizeof k_engine_tables / sizeof k_engine_tables[0]; i++) {
        const uint8_t *p = rom_at(rom, k_engine_tables[i].bank,
                                  k_engine_tables[i].addr,
                                  k_engine_tables[i].len);
        if (add_or_fail(w, MM2_ASSET_TABLE,
                        (uint32_t)MM2_TABLE_ENGINE_BASE + (uint32_t)i, p,
                        k_engine_tables[i].len, "engine table") != 0) {
            return 1;
        }
    }
    return 0;
}

/* ── the manifest ────────────────────────────────────────────────────── */

/* Nametables the ROM stores as metatile streams. */
static const struct { uint32_t id; uint8_t bank; uint8_t z09; uint8_t z08; }
k_nmt_specs[] = {
    { MM2_NMT_TITLE_LOGO_A, 0x07u, 0x8Au, 0x00u },
    { MM2_NMT_TITLE_LOGO_B, 0x07u, 0x8Au, 0x40u },
    { MM2_NMT_START_SELECT, 0x05u, 0x8Du, 0x40u },
    { MM2_NMT_TITLE,        0x05u, 0x8Du, 0x80u },
    { MM2_NMT_POWERS,       0x05u, 0x8Du, 0xC0u }
};

/* Everything the ROM already stores in usable form. */
static const struct {
    MM2AssetType type; uint32_t id; uint8_t bank; uint16_t addr; uint16_t len;
} k_copy_specs[] = {
    { MM2_ASSET_CHR,     MM2_CHR_TITLE_WIPE,          0x09u, 0xB000u, 2560u },
    { MM2_ASSET_PALETTE, MM2_PAL_TITLE_A,             0x0Du, 0x84DDu,   32u },
    { MM2_ASSET_PALETTE, MM2_PAL_TITLE_B,             0x0Du, 0x84FDu,   32u },
    { MM2_ASSET_PALETTE, MM2_PAL_STAGE_SELECT_FLASH,  0x0Du, 0x8499u,   64u },
    { MM2_ASSET_PALETTE, MM2_PAL_DEV_TEXT_FADE,       0x0Du, 0xAE54u,   32u },
    { MM2_ASSET_TEXT,    MM2_TEXT_INTRO_STORY,        0x0Du, 0xAD46u,  270u },
    { MM2_ASSET_TEXT,    MM2_TEXT_DEV_SCREEN,         0x0Du, 0xAE95u,   98u }
};

static int add_or_fail(MM2AssetWriter *w, MM2AssetType t, uint32_t id,
                       const uint8_t *p, size_t n, const char *what)
{
    if (p == NULL) {
        fprintf(stderr, "extract: %s is outside this ROM\n", what);
        return 1;
    }
    if (!mm2_asset_writer_add(w, t, id, p, n)) {
        fprintf(stderr, "extract: cannot add %s\n", what);
        return 1;
    }
    return 0;
}


/* ── entry points ────────────────────────────────────────────────────── */

bool mm2_assets_build_from_prg(const uint8_t *prg, size_t prg_size,
                               const uint8_t source_sha1[20],
                               uint8_t **out_data, size_t *out_len)
{
    Rom             rom;
    MM2AssetWriter *w;
    uint8_t         nmt[NMT_BYTES];
    uint8_t        *anim = NULL;
    size_t          anim_len = 0u;
    unsigned        i;
    bool            ok = false;

    if (prg == NULL || prg_size == 0u || out_data == NULL || out_len == NULL) {
        return false;
    }
    *out_data = NULL;
    *out_len  = 0u;

    rom.prg  = prg;
    rom.size = prg_size;

    w = mm2_asset_writer_new(source_sha1);
    if (w == NULL) { return false; }

    for (i = 0u; i < sizeof k_nmt_specs / sizeof k_nmt_specs[0]; i++) {
        if (expand_nametable(&rom, k_nmt_specs[i].bank, k_nmt_specs[i].z09,
                             k_nmt_specs[i].z08, nmt) != 0) {
            fprintf(stderr, "extract: nametable %u did not expand\n",
                    (unsigned)k_nmt_specs[i].id);
            goto done;
        }
        if (add_or_fail(w, MM2_ASSET_NAMETABLE, k_nmt_specs[i].id,
                        nmt, NMT_BYTES, "nametable") != 0) { goto done; }
    }

    if (extract_reversed_nametable(&rom, 0x0Du, 0xB2F1u, nmt) != 0) {
        fprintf(stderr, "extract: difficulty screen is outside this ROM\n");
        goto done;
    }
    if (add_or_fail(w, MM2_ASSET_NAMETABLE, MM2_NMT_DIFF_SELECT,
                    nmt, NMT_BYTES, "diff-select nametable") != 0) { goto done; }
    /* The SCROLL_IN1 tail streams the same 960 tile bytes row by row. */
    if (add_or_fail(w, MM2_ASSET_NAMETABLE, MM2_NMT_SCROLL_ROWS,
                    nmt, NMT_TILES, "scroll rows") != 0) { goto done; }

    for (i = 0u; i < sizeof k_copy_specs / sizeof k_copy_specs[0]; i++) {
        const uint8_t *p = rom_at(&rom, k_copy_specs[i].bank,
                                  k_copy_specs[i].addr, k_copy_specs[i].len);
        if (add_or_fail(w, k_copy_specs[i].type, k_copy_specs[i].id,
                        p, k_copy_specs[i].len, "copied chunk") != 0) {
            goto done;
        }
    }

    if (add_engine_tables(&rom, w) != 0) {
        fprintf(stderr, "extract: engine tables are outside this ROM\n");
        goto done;
    }

    if (add_ending_sprite_offsets(&rom, w) != 0) {
        fprintf(stderr, "extract: ending sprite pointers are outside this ROM\n");
        goto done;
    }

    if (add_metatile_tables(&rom, w) != 0) {
        fprintf(stderr, "extract: metatile tables are outside this ROM\n");
        goto done;
    }

    if (extract_title_anim(&rom, 0x0Du, &anim, &anim_len) != 0) {
        fprintf(stderr, "extract: title animation tables are outside this ROM\n");
        goto done;
    }
    if (add_or_fail(w, MM2_ASSET_ANIM, MM2_ANIM_TITLE_SPRITES,
                    anim, anim_len, "title animation") != 0) { goto done; }

    if (!mm2_asset_writer_finish(w, out_data, out_len)) {
        fprintf(stderr, "extract: cannot serialise pack\n");
        goto done;
    }

    /* Re-open what we just built: a pack our own reader rejects must never
     * reach a caller, let alone the disk. */
    {
        MM2AssetPack   p;
        MM2AssetStatus st = mm2_asset_pack_open(&p, *out_data, *out_len);
        if (st != MM2_ASSET_OK) {
            fprintf(stderr, "extract: self-check failed: %s\n",
                    mm2_asset_status_str(st));
            free(*out_data);
            *out_data = NULL;
            *out_len  = 0u;
            goto done;
        }
    }
    ok = true;

done:
    free(anim);
    mm2_asset_writer_free(w);
    return ok;
}

bool mm2_assets_build_from_ines(const uint8_t *ines, size_t size,
                                uint8_t **out_data, size_t *out_len)
{
    size_t off, prg_size;

    if (ines == NULL || size < 16u) { return false; }
    if (ines[0] != 'N' || ines[1] != 'E' || ines[2] != 'S' || ines[3] != 0x1Au) {
        return false;
    }
    off      = 16u + ((ines[6] & 0x04u) ? 512u : 0u);
    prg_size = (size_t)ines[4] * PRG_BANK_SIZE;
    if (off + prg_size > size) { return false; }

    return mm2_assets_build_from_prg(ines + off, prg_size, NULL,
                                     out_data, out_len);
}

uint8_t *(*mm2_assets_rom_reader)(const char *path, size_t *len);

bool mm2_assets_build_from_rom_file(const char *rom_path,
                                    uint8_t **out_data, size_t *out_len)
{
    size_t   n = 0u;
    uint8_t *raw;
    bool     ok;

    if (rom_path == NULL || out_data == NULL || out_len == NULL) { return false; }
    *out_data = NULL;
    *out_len  = 0u;

    if (mm2_assets_rom_reader != NULL) {          /* the host's: another copy, rebuilt */
        raw = mm2_assets_rom_reader(rom_path, &n);
    } else {
        FILE *fp = fopen(rom_path, "rb");
        long  l;
        if (fp == NULL) { return false; }
        fseek(fp, 0, SEEK_END);
        l = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        raw = (l > 0) ? (uint8_t *)malloc((size_t)l) : NULL;
        if (raw != NULL && fread(raw, 1u, (size_t)l, fp) != (size_t)l) { free(raw); raw = NULL; }
        fclose(fp);
        n = (raw != NULL) ? (size_t)l : 0u;
    }
    if (raw == NULL || n == 0u) { free(raw); return false; }

    ok = mm2_assets_build_from_ines(raw, n, out_data, out_len);
    free(raw);
    return ok;
}

bool mm2_assets_open_from_rom_file(const char *rom_path,
                                   struct MM2AssetPack *pack,
                                   uint8_t **out_data, size_t *out_len)
{
    if (pack == NULL) { return false; }
    if (!mm2_assets_build_from_rom_file(rom_path, out_data, out_len)) {
        return false;
    }
    if (mm2_asset_pack_open(pack, *out_data, *out_len) != MM2_ASSET_OK) {
        free(*out_data);
        *out_data = NULL;
        *out_len  = 0u;
        return false;
    }
    return true;
}
