/* port_rom_id.h -- which Mega Man an iNES file is, by its content.
 *
 * NOT ROM content: the port's own table of the dumps it plays (the iNES
 * shape and a CRC-32 of the part the port reads), shared by every host that
 * takes a ROM from the player -- the SDL build's LOAD ROMS screen, a file
 * dropped on its window, the web page's picker.  The name a file has never
 * matters: a ROM is the game its bytes say it is.
 *
 * Every game is looked up the same way, MM1 to MM6: no game is special here
 * (what a host can run with which ROMs is the host's business, not this
 * table's: docs/ANY_ROM_PLAN.md).
 */
#ifndef PORT_ROM_ID_H
#define PORT_ROM_ID_H

#include <stddef.h>
#include <stdint.h>

#define PORT_ROM_GAMES 6            /* games 1..6; 0 = none */

/* One dump the port knows. */
typedef struct {
    uint8_t  game;                  /* 1-6 */
    int16_t  mapper;                /* iNES mapper, or -1: any */
    uint8_t  prg16;                 /* header byte 4: 16 KB PRG units */
    uint8_t  chr8;                  /* header byte 5: 8 KB CHR units */
    uint8_t  body;                  /* PORT_ROM_BODY_*: what the CRC covers */
    uint32_t crc;                   /* CRC-32 of that */
    const char *name;               /* uppercase, e.g. "MEGA MAN III (USA)" */
} PortRomKnown;

/* PRG only, after the header and any 512-byte trainer (the way the SDL
 * build's MM1/MM2 loader reads it); or PRG then CHR straight after the
 * 16-byte header (the way the MMC3 games are bound, mm3_rom_bind_game). */
enum { PORT_ROM_BODY_PRG = 0, PORT_ROM_BODY_PRG_CHR = 1 };

typedef struct {
    uint8_t     game;               /* 1-6; 0 = not one the port can use */
    uint8_t     verified;           /* 1: a known dump's CRC; 0: see below */
    const char *what;               /* uppercase, safe for the 3x5 menu font:
                                       the dump's name, or why it was refused */
} PortRomId;

/* The table the port uses. */
extern const PortRomKnown port_rom_known[];
extern const size_t       port_rom_known_count;

/* Identify an iNES image.  A CRC match is verified.  Else the ROM locator
 * (port_rom_locate.h) looks for a game's data anywhere in the file: all of it
 * found is verified too (the same bytes, laid out differently); most of it
 * found is a CLOSE MATCH the port runs unverified.  One case is accepted
 * unverified: Mega Man II's shape (mapper 1, 256 KB PRG, CHR-RAM) with its
 * CAPCOM credit where the US game has it -- a dump the table has not met,
 * which the host may still run (the SDL build always has).  Anything else
 * is refused with a reason ("NOT AN NES ROM", "UNKNOWN DUMP - IF IT IS
 * MEGA MAN IV OR VI, USE THE USA ONE" for a file of a known game's shape,
 * ...). */
PortRomId port_rom_identify(const uint8_t *ines, size_t len);

/* 1 when the file is a dump the table knows by CRC (no locating). */
int port_rom_identify_known(const uint8_t *ines, size_t len);

/* The same against a caller's table (the unit tests' synthetic dumps). */
PortRomId port_rom_identify_in(const uint8_t *ines, size_t len,
                               const PortRomKnown *table, size_t count);

/* The standard CRC-32 (zlib's). */
uint32_t port_rom_crc32(const uint8_t *p, size_t n);

/* "MEGA MAN", "MEGA MAN II" ... "MEGA MAN VI" (the boot select's names), and
 * the conventional file name ("mm1.nes" ...); "" for another game number. */
const char *port_rom_game_name(int game);
const char *port_rom_file_name(int game);

#endif /* PORT_ROM_ID_H */
