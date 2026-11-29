/*
 * mm2_metatile.h — metatile collision lookups against the player's assets.
 *
 * A 16x16 metatile is four 8x8 quadrants; each quadrant's TSA byte carries its
 * collision class in the top two bits, and the metatile takes the strongest
 * class any quadrant has.  The extractor derives these tables from the stage
 * banks' own TSA and mapset data (see src/tools/mm2_asset_extract.c); nothing
 * is baked into this tree.
 *
 * Zones 0-13 each resolve to one of the eight stage banks -- the six Wily
 * stages reuse the robot masters' banks -- so a zone picks its own stage's
 * table.  Zones 14-15 have no stage bank of their own and fall back to the
 * usage-weighted table built from all eight.
 */
#ifndef MM2_METATILE_H
#define MM2_METATILE_H

#include "core/mm2_asset_pack.h"

#define MM2_METATILE_ZONE_COUNT 16u
/* Zones at or above this index have no stage bank; they use the global table. */
#define MM2_METATILE_ZONE_GLOBAL 14u

/* The 256-byte solidity table for `zone` (1 = blocking), or NULL when the pack
 * has no such chunk.  Callers must handle NULL: there is no baked fallback. */
static inline const uint8_t *mm2_metatile_solid_table(const MM2AssetPack *pack,
                                                      uint8_t zone)
{
    uint32_t id = (zone < MM2_METATILE_ZONE_GLOBAL)
                ? ((uint32_t)MM2_TABLE_METATILE_SOLID_ZONE
                   + (uint32_t)(zone & (MM2_METATILE_ZONE_BANKS - 1u)))
                : (uint32_t)MM2_TABLE_METATILE_SOLID;
    return mm2_asset_get_sized(pack, MM2_ASSET_TABLE, id,
                               MM2_METATILE_TABLE_LEN);
}

/* The 256-byte class table for `zone` (MM2MetatileClass values), or NULL. */
static inline const uint8_t *mm2_metatile_class_table(const MM2AssetPack *pack,
                                                      uint8_t zone)
{
    uint32_t id = (zone < MM2_METATILE_ZONE_GLOBAL)
                ? ((uint32_t)MM2_TABLE_METATILE_CLASS_ZONE
                   + (uint32_t)(zone & (MM2_METATILE_ZONE_BANKS - 1u)))
                : (uint32_t)MM2_TABLE_METATILE_CLASS;
    return mm2_asset_get_sized(pack, MM2_ASSET_TABLE, id,
                               MM2_METATILE_TABLE_LEN);
}

#endif /* MM2_METATILE_H */
