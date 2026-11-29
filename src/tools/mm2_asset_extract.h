/*
 * mm2_asset_extract.h — build an asset pack from a PRG image.
 *
 * Separated from the CLI so that anything already holding the user's ROM --
 * the SDL front end at startup, the ROM-parity tests, the trace harnesses --
 * can obtain assets without shelling out to a tool or reading a file from
 * disk.  This is the only compilation unit in the tree that knows which bank
 * and address a given asset came from; see include/core/mm2_asset_pack.h.
 */
#ifndef MM2_ASSET_EXTRACT_H
#define MM2_ASSET_EXTRACT_H

#include "mm2_types.h"

struct MM2AssetPack;

/* Build a pack from a raw PRG payload (header already stripped).
 *
 * On success writes a newly allocated buffer to *out_data, which the caller
 * frees, and returns true.  Returns false if any asset falls outside the
 * image -- so a truncated or foreign ROM fails here rather than rendering
 * garbage later.  `source_sha1` may be NULL; it is recorded as provenance. */
bool mm2_assets_build_from_prg(const uint8_t *prg, size_t prg_size,
                               const uint8_t source_sha1[20],
                               uint8_t **out_data, size_t *out_len);

/* Convenience for hosts that have an iNES file rather than a PRG payload:
 * validates the header, locates the PRG, then calls the above. */
bool mm2_assets_build_from_ines(const uint8_t *ines, size_t size,
                                uint8_t **out_data, size_t *out_len);

/* Read an iNES file from disk and build a pack from it.  Hosts, tools and
 * ROM-driven tests use this so that "where the assets come from" is one call
 * in one place rather than a ROM-parsing detail repeated per caller. */
/* How the _rom_file functions read the file: NULL, as it is; a host may set
 * a reader that returns a malloc'd image (the SDL build: port_rom_load, so a
 * copy the ROM locator rebuilt is read in the reference layout). */
extern uint8_t *(*mm2_assets_rom_reader)(const char *path, size_t *len);

bool mm2_assets_build_from_rom_file(const char *rom_path,
                                    uint8_t **out_data, size_t *out_len);

/* Build from `rom_path` and open the result in one step.  `*out_data` is the
 * backing buffer the caller must keep alive for as long as `pack` is used,
 * and must free.  Returns false, with nothing allocated, on any failure. */
bool mm2_assets_open_from_rom_file(const char *rom_path,
                                   struct MM2AssetPack *pack,
                                   uint8_t **out_data, size_t *out_len);

#endif /* MM2_ASSET_EXTRACT_H */
