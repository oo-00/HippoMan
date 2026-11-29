/* port_rom_locate.h -- find a game's data in any copy of its ROM.
 *
 * The port is lifted from one dump of each game (port_rom_id.h's table) and
 * reads that dump's banks at that dump's addresses.  Players own other copies:
 * a different or junk-filled header, a 512-byte trainer, an overdump with
 * banks repeated, banks in another order, no header at all, a later revision
 * or re-release that moved or touched a few things.  Rather than list every
 * one, the locator looks for the data itself.
 *
 * The port carries, per game, a 64-bit hash of every 256-byte block of the
 * reference body (port_rom_prints.inc, made by tools/rom_prints.py; a hash
 * can't give a block back, so it holds nothing of the game).  The same hash
 * rolled over the player's file, one byte at a time, finds each block wherever
 * that copy keeps it.  The rebuilt image is the reference layout filled from
 * the player's own bytes: every block found where the hash found it, and a
 * block found nowhere (a revision's change) taken from where its neighbours
 * say it sits.  All blocks found means the rebuild IS the reference, byte for
 * byte.  Most of them found (PORT_ROM_ACCEPT_PERMILLE) means a close copy the
 * port can still run, maybe with the odd difference where the copy differs.
 */
#ifndef PORT_ROM_LOCATE_H
#define PORT_ROM_LOCATE_H

#include <stddef.h>
#include <stdint.h>

#include "core/port_rom_id.h"

#define PORT_ROM_BLOCK           256u
#define PORT_ROM_ACCEPT_PERMILLE 900u     /* found/blocks needed to run a copy */

/* One game's reference, as the locator knows it. */
typedef struct {
    uint8_t         prg16, chr8;          /* iNES shape, header bytes 4, 5 */
    uint8_t         flags6, flags7;       /* header bytes 6, 7 (mapper, mirroring) */
    uint32_t        blocks;               /* body / PORT_ROM_BLOCK */
    const uint64_t *hash;                 /* [blocks] */
} PortRomPrints;

typedef struct {
    uint8_t  game;                        /* 1-6: the best-scoring game; 0: none found at all */
    uint8_t  exact;                       /* every block found: the reference, byte for byte */
    uint32_t found, blocks;               /* blocks of game's reference found in the file */
} PortRomLocate;

/* Which game's blocks the file holds most of (any bytes: iNES or not). */
PortRomLocate port_rom_locate(const uint8_t *data, size_t len);

/* found*1000 >= PERMILLE*blocks: a copy the port runs. */
int port_rom_locate_ok(const PortRomLocate *l);

/* `game`'s reference layout rebuilt from data: a malloc'd iNES image (the
 * reference header and body) of *out_len bytes, and what was found in *info.
 * NULL on no memory or no such game. */
uint8_t *port_rom_rebuild(int game, const uint8_t *data, size_t len,
                          size_t *out_len, PortRomLocate *info);

/* A body already in game's layout (after the 16-byte header): the reference's
 * CRC, or enough of its blocks in their own places.  The lifts' CRC gates
 * take this as their accept hook (mm3_mmc3.h, the SDL host's MM1 checks). */
int port_rom_body_ok(int game, const uint8_t *body, size_t n);

/* The ROM file at `path` as the port should run it: the file itself when it
 * is a dump the table knows by CRC, else the locator's rebuild when it finds
 * a game, else the file as it is (for the caller to refuse).  malloc'd; NULL
 * when it can't be read.  *id says what it is (port_rom_identify). */
uint8_t *port_rom_load(const char *path, size_t *len, PortRomId *id);

/* The tables (tests). */
const PortRomPrints *port_rom_prints(int game);

#endif /* PORT_ROM_LOCATE_H */
