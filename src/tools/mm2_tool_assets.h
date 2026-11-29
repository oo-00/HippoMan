/*
 * mm2_tool_assets.h — asset source for the trace and view tools.
 *
 * Same contract as the game: the title/menu screens draw from the player's
 * extracted assets, never from a copy baked into this tree.  A tool that
 * already knows its ROM path calls mm2_tool_assets_load(path) once in main and
 * then passes g_assets wherever the screens need it.
 */
#ifndef MM2_TOOL_ASSETS_H
#define MM2_TOOL_ASSETS_H

#include <stdio.h>

#include "core/mm2_asset_pack.h"
#include "tools/mm2_asset_extract.h"

static const MM2AssetPack *g_assets;

/* Build the pack from `rom_path` and publish it as g_assets.  Returns 0 on
 * success.  On failure g_assets stays NULL, the screens draw nothing, and the
 * reason is on stderr -- a tool that silently emitted blank frames would look
 * like a rendering regression rather than a missing ROM. */
static int mm2_tool_assets_load(const char *rom_path)
{
    static MM2AssetPack  s_pack;
    static uint8_t      *s_data;
    static size_t        s_len;

    if (rom_path == NULL || rom_path[0] == '\0') { rom_path = "mm2.nes"; }
    if (!mm2_assets_open_from_rom_file(rom_path, &s_pack, &s_data, &s_len)) {
        fprintf(stderr, "assets: cannot extract from \"%s\"\n", rom_path);
        g_assets = NULL;
        return 1;
    }
    g_assets = &s_pack;
    return 0;
}

#endif /* MM2_TOOL_ASSETS_H */
