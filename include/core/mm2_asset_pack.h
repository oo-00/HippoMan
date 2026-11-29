/*
 * mm2_asset_pack.h — the port's content-typed asset container.
 *
 * WHY THIS EXISTS.  The port reimplements the game's code; the game's *data*
 * belongs to Capcom and must never be baked into our source or our binaries.
 * It is extracted from the user's own ROM into a pack file that lives beside
 * their save data and is never redistributed by us.  See
 * docs/COPYRIGHT_COMPLIANCE.md.
 *
 * WHY CONTENT-TYPED, NOT BANK-KEYED.  A pack is addressed by *what the data is*
 * (nametable 3, palette 1, CHR set 2) and never by where it sat in the PRG.
 * That is what lets the same reader serve three futures that have no ROM
 * layout to honour: an HD graphics pack that replaces only the CHR chunks, a
 * level editor that rewrites only the geometry chunks, and an all-original fan
 * game that ships a complete pack and needs no ROM at all.  Accordingly the
 * extractor stores *decoded* content — an expanded nametable, not the ROM's
 * compressed metatile stream — because that is the form an editor or a
 * replacement pack can actually produce.
 *
 * FORMAT (little-endian, all offsets from the start of the file):
 *
 *   header, 40 bytes
 *     0   char     magic[8]      "MM2PACK\0"
 *     8   uint32   version       MM2_ASSET_PACK_VERSION
 *    12   uint32   chunk_count
 *    16   uint32   dir_offset    always 40
 *    20   uint8    source_sha1[20]   SHA-1 of the PRG this was built from;
 *                                    all-zero for a pack with no ROM origin
 *                                    (an original-content pack).
 *
 *   directory, chunk_count × 16 bytes, sorted by (type, id)
 *     0   uint32   type          one of MM2AssetType
 *     4   uint32   id            which one of that type
 *     8   uint32   offset
 *    12   uint32   length
 *
 *   payload
 *
 * The reader is read-only, allocation-free and endian-safe: it borrows a byte
 * buffer the caller owns and hands back pointers into it.
 */
#ifndef MM2_ASSET_PACK_H
#define MM2_ASSET_PACK_H

#include "mm2_types.h"

#define MM2_ASSET_PACK_MAGIC    "MM2PACK\0"
#define MM2_ASSET_PACK_MAGIC_LEN 8u
#define MM2_ASSET_PACK_VERSION  1u
#define MM2_ASSET_PACK_HEADER   40u
#define MM2_ASSET_PACK_DIRENT   16u

/* Content types.  Four-character codes so a hex dump of a pack is readable. */
typedef enum MM2AssetType {
    MM2_ASSET_NAMETABLE = 0x20544D4Eu, /* "NMT " 1024 B: 960 tile + 64 attr   */
    MM2_ASSET_CHR       = 0x20524843u, /* "CHR " raw 2bpp tile bitmaps        */
    MM2_ASSET_PALETTE   = 0x204C4150u, /* "PAL " 32 B NES palette rows        */
    MM2_ASSET_TEXT      = 0x54584554u, /* "TEXT" tile-index text streams      */
    MM2_ASSET_ANIM      = 0x4D494E41u, /* "ANIM" sprite animation frame lists */
    MM2_ASSET_VRAMSEQ   = 0x51455356u, /* "VSEQ" PPU address/data command     */
    MM2_ASSET_TABLE     = 0x20204254u  /* "TB  " engine parameter tables      */
} MM2AssetType;

/* ── ids ──────────────────────────────────────────────────────────────────
 * Named by what the player sees, not by the ROM label that produced them.
 * The ROM provenance of each lives in the extractor, which is the only place
 * that should ever know a bank number. */

typedef enum MM2AssetNametable {
    MM2_NMT_TITLE_LOGO_A = 0u,  /* title screen, CIRAM bank A ($2000) */
    MM2_NMT_TITLE_LOGO_B,       /* title screen, CIRAM bank B ($2800) — sky */
    MM2_NMT_TITLE,              /* post-scroll title nametable             */
    MM2_NMT_START_SELECT,       /* START / PASSWORD screen                 */
    MM2_NMT_POWERS,             /* password powers grid                    */
    MM2_NMT_DIFF_SELECT,        /* difficulty select, ROM's two rows       */
    MM2_NMT_SCROLL_ROWS,        /* SCROLL_IN1 streamed tile rows (960 B)   */
    MM2_NMT_COUNT
} MM2AssetNametable;

typedef enum MM2AssetChr {
    MM2_CHR_TITLE_WIPE = 0u,    /* LA17C title-wipe tile bitmaps (2560 B) */
    MM2_CHR_COUNT
} MM2AssetChr;

typedef enum MM2AssetPalette {
    MM2_PAL_TITLE_A = 0u,
    MM2_PAL_TITLE_B,
    MM2_PAL_MENU,
    MM2_PAL_STAGE_SELECT_FLASH, /* 64 B: two rows                         */
    MM2_PAL_DEV_TEXT_FADE,      /* 32 B fade ramp indexed by the countdown */
    MM2_PAL_COUNT
} MM2AssetPalette;

typedef enum MM2AssetText {
    MM2_TEXT_INTRO_STORY = 0u,  /* 10 × 27 tile indices, the opening crawl */
    MM2_TEXT_DEV_SCREEN,        /* boot credits / copyright screen         */
    MM2_TEXT_WEAPON_GET,        /* weapon-get name strings                 */
    MM2_TEXT_PASSWORD_GRID,     /* password screen labels                  */
    MM2_TEXT_COUNT
} MM2AssetText;

typedef enum MM2AssetAnim {
    MM2_ANIM_TITLE_SPRITES = 0u, /* LA75F: 16 frame lists, packed          */
    MM2_ANIM_COUNT
} MM2AssetAnim;

/* Engine parameter tables.  Each metatile table is 256 bytes, one entry per
 * metatile id.  The per-zone tables are what a given stage's own TSA says;
 * the two unsuffixed ones resolve a metatile id that different stages disagree
 * about by majority usage across all eight stage banks, for callers that have
 * no zone in hand.
 *
 * MM2_TABLE_METATILE_*_ZONE is a base: add the zone's stage bank (zone & 7,
 * since the six Wily stages reuse the eight robot-master banks). */
/* The MM2_ASSET_TABLE id space is split in two.  Ids below
 * MM2_TABLE_ENGINE_BASE are curated: each one means something nameable, and
 * they are added by hand as content gets understood.  At and above the base
 * sits the generated engine-table block (include/core/mm2_engine_tables.h),
 * a dense index over the frame loop's parameter tables.  Keeping them apart
 * means regenerating that block can never renumber a curated id. */
typedef enum MM2AssetTableId {
    MM2_TABLE_METATILE_SOLID      = 0u,   /* 256 B, usage-weighted         */
    MM2_TABLE_METATILE_CLASS      = 1u,   /* 256 B, usage-weighted         */
    MM2_TABLE_METATILE_SOLID_ZONE = 16u,  /* +0..7, per stage bank         */
    MM2_TABLE_METATILE_CLASS_ZONE = 32u,  /* +0..7, per stage bank         */
    MM2_TABLE_ENDING_SPRITE_OFF   = 48u,  /* 8 x uint16 LE, see below      */
    MM2_TABLE_ENGINE_BASE         = 256u  /* generated block starts here   */
} MM2AssetTableId;

/* Collision classes, strongest first -- the value a metatile's class table
 * entry holds.  A 16x16 metatile is four 8x8 quadrants and takes the strongest
 * class any quadrant carries. */
typedef enum MM2MetatileClass {
    MM2_METATILE_PASSABLE = 0u,
    MM2_METATILE_SOLID    = 1u,
    MM2_METATILE_LADDER   = 2u,
    MM2_METATILE_HAZARD   = 3u
} MM2MetatileClass;

/* The ending's sprite-frame offsets.  The ROM keeps them as a split lo/hi
 * pointer table ($8700/$8708); the extractor subtracts the data's own base so
 * the pack carries offsets, which is what a replacement pack can supply
 * without pretending to a 6502 address map. */
#define MM2_ENDING_SPRITE_FRAMES 8u
#define MM2_ENDING_SPRITE_OFF_LEN (MM2_ENDING_SPRITE_FRAMES * 2u)

#define MM2_METATILE_TABLE_LEN 256u
#define MM2_METATILE_ZONE_BANKS  8u

/* ── reader ───────────────────────────────────────────────────────────── */

typedef struct MM2AssetPack {
    const uint8_t *data;       /* caller-owned; must outlive the pack       */
    size_t         size;
    uint32_t       version;
    uint32_t       chunk_count;
    uint32_t       dir_offset;
    uint8_t        source_sha1[20];
} MM2AssetPack;

typedef enum MM2AssetStatus {
    MM2_ASSET_OK = 0,
    MM2_ASSET_ERR_ARGS,        /* NULL pointer or zero size                 */
    MM2_ASSET_ERR_MAGIC,       /* not a pack file                           */
    MM2_ASSET_ERR_VERSION,     /* pack is from a newer format               */
    MM2_ASSET_ERR_TRUNCATED,   /* directory or a chunk runs past the end    */
    MM2_ASSET_ERR_NOT_FOUND    /* no chunk with that (type, id)             */
} MM2AssetStatus;

/* Validate `data` and populate `pack`.  Every directory entry is bounds-checked
 * here, so a successful open means mm2_asset_get can never hand back a pointer
 * outside the buffer.  `pack` borrows `data`; it does not copy. */
MM2AssetStatus mm2_asset_pack_open(MM2AssetPack *pack,
                                   const uint8_t *data, size_t size);

/* Look up one chunk.  On success *out_ptr points into the pack buffer and
 * *out_len is its length.  Either out parameter may be NULL. */
MM2AssetStatus mm2_asset_get(const MM2AssetPack *pack,
                             MM2AssetType type, uint32_t id,
                             const uint8_t **out_ptr, size_t *out_len);

/* mm2_asset_get with an expected length; MM2_ASSET_ERR_TRUNCATED if the chunk
 * is a different size.  Use for fixed-size content (nametables, palettes) so a
 * malformed or mismatched pack fails at the boundary, not mid-render. */
const uint8_t *mm2_asset_get_sized(const MM2AssetPack *pack,
                                   MM2AssetType type, uint32_t id,
                                   size_t expect_len);

/* Human-readable status, for tool diagnostics. */
const char *mm2_asset_status_str(MM2AssetStatus st);

/* ── writer (extractor-side only) ─────────────────────────────────────────
 * Kept in the same translation unit as the reader so the two halves of the
 * format cannot drift.  Not used by the game core. */

typedef struct MM2AssetWriter MM2AssetWriter;

MM2AssetWriter *mm2_asset_writer_new(const uint8_t source_sha1[20]);
void            mm2_asset_writer_free(MM2AssetWriter *w);
/* Copies `len` bytes.  Returns false on allocation failure or a duplicate
 * (type, id) — a duplicate is a bug in the extractor, not a recoverable case. */
bool            mm2_asset_writer_add(MM2AssetWriter *w,
                                     MM2AssetType type, uint32_t id,
                                     const uint8_t *data, size_t len);
/* Serialise into a newly allocated buffer the caller frees. */
bool            mm2_asset_writer_finish(MM2AssetWriter *w,
                                        uint8_t **out_data, size_t *out_len);

#endif /* MM2_ASSET_PACK_H */
