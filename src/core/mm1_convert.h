/* mm1_convert.h — build an MM2-format zone bank from a Mega Man 1 stage.
 *
 * NOT a lift.  The port plays Mega Man 1 stages on the MM2 engine
 * (docs/MM1_PORT_PLAN.md): at load time this reads a stage out of the player's
 * own mm1.nes and writes the 16 KB bank the MM2 engine reads a zone's stage
 * data from ($8000-$BFFF; layout in docs/MM1_PORT_PLAN.md §M1).  The host
 * serves that bank as a virtual PRG bank and points the zone at it
 * (MM2FrameState.port_zone_bank).
 *
 * Only addresses are hard-coded here, never MM1 data: every byte written comes
 * from mm1_prg or from the MM2 zone bank passed in (docs/COPYRIGHT_COMPLIANCE.md).
 *
 * What is converted (M1): the robot half of the bank -- 32x32 blocks and
 * attributes, the screens (MM1's screen-id indirection expanded, one page per
 * screen), the scroll path, the three checkpoints, the background CHR list and
 * the background palette.  Mega Man's own sprite CHR, the sprite palettes and
 * the enemy sprite sets are kept from the MM2 zone the stage stands in for.
 * Enemy and item lists are empty (M3).
 */
#ifndef MM1_CONVERT_H
#define MM1_CONVERT_H

#include <stddef.h>
#include <stdint.h>

#define MM1_PRG_BANKS   8u
#define MM1_BANK_SIZE   0x4000u
#define MM1_STAGE_COUNT 10u   /* Cut Ice Bomb Fire Elec Guts Wily1-4 */

/* The port block: a converted bank's $B300-$B3FF, read by the MM2 door and
 * boss code in place of its zone-keyed tables (L9061/L906F) and to draw MM1's
 * own doors.  Offsets within the block. */
#define MM1_PB_OFFSET        0x3300u   /* bank offset of $B300 */
#define MM1_PB_LEN           0x0100u
#define MM1_PB_MAGIC         0x00u     /* MM1_PB_MAGIC_VALUE when present */
#define MM1_PB_MAGIC_VALUE   0x31u
#define MM1_PB_BOSS_PAGE     0x01u     /* stands in for L906F */
#define MM1_PB_DOOR1_PAGE    0x02u     /* first door opens leaving this page */
#define MM1_PB_DOOR2_PAGE    0x03u     /* second door ($FF = none) */
#define MM1_PB_DOOR1_SCRIPT  0x04u     /* offsets into the scripts at +$80 */
#define MM1_PB_DOOR2_SCRIPT  0x05u
#define MM1_PB_CLOSE_SCRIPT  0x06u
#define MM1_PB_MM1_STAGE     0x07u     /* 1-10 */
#define MM1_PB_BLANK_TILE    0x08u     /* a BG tile of solid colour 0 ($FF none):
                                          the weapon menu's box ($40/$41 in MM2's
                                          shared BG tiles) is drawn with it */
#define MM1_PB_CC47          0x09u     /* 2 B: the collision codes of raw
                                          classes 2/3, in place of the zone's
                                          $CC47 pair, when MM1_PB_CC47_ON (a
                                          stage the zone cannot express: Ice) */
#define MM1_PB_CC47_ON       0x0Bu
#define MM1_PB_DOOR1_PAL_ON  0x0Cu     /* the BG palette below loads through door 1 */
#define MM1_PB_NO_CLOSE      0x0Du     /* no door closes behind the boss (Wily 4) */
#define MM1_PB_CKPT_ACTIVE   0x0Eu     /* 2 B: the screens from which checkpoints
                                          1 and 2 count (7:C2D4/C2E0); in Wily
                                          1-3 not the respawn screen            */
#define MM1_PB_DOOR1_PAL     0x10u     /* 16 B: MM1 open_door_not_boss_background_
                                          palettes_table[stage] (5:9F0D)        */
#define MM1_PB_BOSS_PAL      0x20u     /* 16 B: the stage's alternative BG palette
                                          ($8CC0), flashed on the boss's entry  */
#define MM1_PB_DOORS         0x40u     /* MM1 $8F40-$8FFF verbatim: */
#define MM1_PB_DOOR_FRAMES   0x40u     /*   4 x 16x16 id (TL BL TR BR) per frame */
#define MM1_PB_DOOR_ATTRS    0x70u     /*   full attribute byte per frame */
#define MM1_PB_DOOR_SCRIPTS  0x80u     /*   n, n x {pos, frame}; pos = x>>5 <<5 | y>>3 */

/* MM1 sprite tiles as the port draws them.  MM1 enemy tiles $80-$DF are
 * uploaded to MM2's per-segment set pages, one page up: MM2 tile = MM1 + $20.
 * The always-loaded MM1 tiles the enemy path also uses ($65-$68, $6A, $6B)
 * live in the synthesized common page's free slots $FA-$FF.  Returns 0 for a
 * tile MM1's enemy path never draws. */
static inline uint8_t mm1_spr_remap(uint8_t t)
{
    if (t >= 0x80u && t <= 0xDFu) { return (uint8_t)(t + 0x20u); }
    switch (t) {
    case 0x65u: return 0xFAu;  case 0x66u: return 0xFBu;  case 0x67u: return 0xFCu;
    case 0x68u: return 0xFDu;  case 0x6Au: return 0xFEu;  case 0x6Bu: return 0xFFu;
    default:    return 0u;
    }
}

/* The boss room (M4).  Its set is the MM1 boss screen's own: pages 0-3 as
 * any set (MM1 $80-$BF at MM2 $A0-$DF), then two synthesized pages in the
 * converted bank.  Page 4 (MM2 $E0-$EF) holds the always-loaded MM1 tiles
 * the boss's own sprites use (Cut Man runs on some of Mega Man's tiles) and
 * the boss's projectile tiles ($CC-$CF, the Rolling Cutter); the boss common
 * page (MM2 $F0-$FF) holds the hit spark and blink tiles ($74-$7B) and the
 * enemy-path tiles of the ordinary common page ($FA-$FF). */
#define MM1_BOSS_PAGE4_OFFSET  0x3000u   /* $B000 */
#define MM1_BOSS_COMMON_OFFSET 0x2F00u   /* $AF00 */
/* Refight rooms (Wily 2 and 4, M8): each its own boss common page and page
 * 4, pairs from here ($9B00: common, then page 4). */
#define MM1_REFIGHT_PAGES_OFFSET 0x1B00u
#define MM1_REFIGHT_MAX        4u
/* A Wily boss room whose set pages 0-3 draw palette-0/1 tiles
 * (mm1_boss_set_rotate): its four pages, copied with those rotated. */
#define MM1_BOSS_SET_PAGES_OFFSET 0x2300u

/* The stages whose boss the port runs (their boss room gets the pages
 * below; the others keep MM2's zone boss). */
static inline int mm1_boss_converted(unsigned st) { return st <= 9u; }

/* Per boss (0-5 the Robot Masters, M7; 6 Yellow Devil, 7 Copy Robot, 8
 * CWU-01P, 9/10 the Wily Machine, M8): page 4's 16 MM1 tiles and which are
 * palette-rotated (drawn with MM1 sprite palette 0/1: the boss's
 * projectiles and the palette-1 tiles of its body, which the rotated copy
 * here overrides; no boss draws a tile under both palette pairs). */
static inline uint8_t mm1_boss_page4_source_st(unsigned st, unsigned k)
{
    static const uint8_t src[11][16] = {
        { 0x06u, 0x10u, 0x13u, 0x16u, 0x21u, 0x22u, 0x23u, 0x24u,     /* Cut  */
          0x25u, 0x26u, 0x27u, 0x28u, 0xCCu, 0xCDu, 0xCEu, 0xCFu },
        { 0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0xC5u, 0xC6u, 0xC7u,     /* Ice  */
          0x98u, 0x99u, 0x9Au },
        { 0xCAu, 0xCBu, 0xCCu, 0x8Eu, 0x8Fu, 0x9Du, 0x9Eu, 0x9Fu,     /* Bomb */
          0xD6u, 0xD7u, 0xD8u, 0xD9u },
        { 0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0xC5u, 0xC6u, 0xC7u,     /* Fire */
          0xC8u, 0xC9u, 0xCAu, 0xCBu, 0x8Au, 0xB8u, 0xB9u },
        { 0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0xC5u, 0xC6u, 0xC7u,     /* Elec */
          0xC8u, 0xC9u, 0x97u },
        { 0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0xC5u, 0xC6u, 0xC7u,     /* Guts */
          0xC8u, 0xC9u, 0xCAu, 0xCBu, 0xCCu, 0xCDu, 0xCEu, 0xCFu },
        { 0 },                                                         /* YD   */
        { 0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0xC5u, 0xC6u, 0xC7u,     /* CR   */
          0xC8u, 0xC9u, 0xCAu, 0xCBu, 0xCCu, 0xCDu, 0xCEu, 0xCFu },
        { 0xC8u, 0xC9u, 0xCAu, 0xCBu, 0xCCu, 0xCDu, 0xCEu, 0xCFu },   /* CWU  */
        { 0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0x00u, 0xC6u, 0xC7u,     /* WM   */
          0xC8u, 0xC9u, 0xCAu, 0xCBu, 0xCCu, 0xCDu, 0xCEu, 0xCFu },
        { 0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0x00u, 0xC6u, 0xC7u,     /* WM 2 */
          0xC8u, 0xC9u, 0xCAu, 0xCBu, 0xCCu, 0xCDu, 0xCEu, 0xCFu },
    };
    return (st < 11u && k < 16u) ? src[st][k] : 0u;
}
static inline uint8_t mm1_boss_page4_rotate(unsigned st, unsigned k)
{
    static const uint16_t mask[11] = { 0x0000u, 0x0700u, 0x0FFFu, 0x7000u, 0x07FFu, 0x0000u,
                                       0x0000u, 0xFFFFu, 0x00FFu, 0x005Fu, 0x005Fu };
    return (st < 11u && k < 16u) ? (uint8_t)((mask[st] >> k) & 1u) : 0u;
}

/* A Wily boss room's set-page tiles ($80-$BF) that MM1 draws with palette
 * 0/1, rotated in place (MM1_BOSS_SET_PAGES_OFFSET). */
static inline uint8_t mm1_boss_set_rotate(unsigned st, uint8_t t)
{
    switch (st) {
    case 7u:                                                  /* Copy Robot */
        return (uint8_t)((t >= 0x90u && t <= 0x97u) || (t >= 0xAAu && t <= 0xACu) ||
                         (t >= 0xB0u && t <= 0xB9u) || (t >= 0xBCu && t <= 0xBEu));
    case 8u:                                                  /* CWU-01P    */
        return (uint8_t)((t >= 0x93u && t <= 0x97u) || (t >= 0xA5u && t <= 0xA9u) ||
                         (t >= 0xB3u && t <= 0xB6u));
    case 9u: case 10u:                                        /* Wily Machine */
        return (uint8_t)((t >= 0x80u && t <= 0x82u) || t == 0x89u || t == 0x8Au ||
                         (t >= 0xA2u && t <= 0xAFu) || (t >= 0xB1u && t <= 0xB5u) || t == 0xBDu);
    default:
        return 0u;
    }
}

static inline uint8_t mm1_boss_common_source_st(unsigned st, unsigned k)
{
    static const uint8_t src[16] = {
        0x74u, 0x75u, 0x76u, 0x77u, 0x78u, 0x79u, 0x7Au, 0x7Bu,
        0xFFu, 0x00u, 0x65u, 0x66u, 0x67u, 0x68u, 0x6Au, 0x6Bu,
    };
    /* Guts Man's palette-1 body tiles in the enemy-path slots (nothing
     * draws those in a boss room). */
    static const uint8_t guts[4] = { 0x83u, 0x84u, 0x95u, 0x96u };
    if (st == 5u && k >= 9u && k <= 12u) { return guts[k - 9u]; }
    /* The Wily bosses' explosion ($D6-$D9, palette 1) in the enemy-path
     * slots; the Copy Robot's buster shot ($69) in $6B's. */
    if (st >= 7u && k >= 10u && k <= 13u) { return (uint8_t)(0xD6u + (k - 10u)); }
    if (st == 7u && k == 15u) { return 0x69u; }
    return (k < 16u) ? src[k] : 0u;
}

/* mm1_spr_remap for the boss room's set: the synthesized pages first, so a
 * rotated copy of a body tile wins over the set's own. */
static inline uint8_t mm1_spr_remap_boss_st(unsigned st, uint8_t t)
{
    unsigned k;
    for (k = 0u; k < 16u; ++k) {
        if (mm1_boss_page4_source_st(st, k) == t && t != 0u) { return (uint8_t)(0xE0u + k); }
        if (mm1_boss_common_source_st(st, k) == t && t != 0u) { return (uint8_t)(0xF0u + k); }
    }
    if (t >= 0x80u && t <= 0xBFu) { return (uint8_t)(t + 0x20u); }
    return 0u;
}

/* mm1_spr_remap for Mega Man's MM1 weapon objects (MM1 slots 2-15): the
 * weapon page ($E0-$EF) at MM2 $90-$9F, the Hyper Bomb's explosion ($D6-$D9)
 * at $90-$93 (mm1_build_weapon_bank puts it there), a Guts block's fragment
 * ($FF) in the common page's slot 5 (the boss room's slot 8). */
static inline uint8_t mm1_spr_remap_weapon(uint8_t t, uint8_t boss_room)
{
    if (t >= 0xE0u && t <= 0xEFu) { return (uint8_t)(t - 0x50u); }
    if (t >= 0xD6u && t <= 0xD9u) { return (uint8_t)(t - 0x46u); }
    if (t == 0xFFu) { return boss_room ? 0xF8u : 0xF5u; }   /* a Guts block fragment */
    return 0u;
}

/* The common page's 16 tiles (MM2 $F0-$FF): the MM1 sprite tile each comes
 * from (0 = unused) and whether its pixels are palette-rotated (tiles drawn
 * with MM1 sprite palettes 0/1). */
static inline uint8_t mm1_common_tile_source(unsigned k)
{
    static const uint8_t src[16] = {
        0xD0u, 0xD1u, 0xD2u, 0xD3u, 0xD4u, 0xFFu, 0xD6u, 0xD7u,
        0xD8u, 0xD9u, 0x65u, 0x66u, 0x67u, 0x68u, 0x6Au, 0x6Bu,
    };
    return (k < 16u) ? src[k] : 0u;
}
static inline uint8_t mm1_common_tile_rotate(unsigned k)
{
    /* $D3 score ball and $6A bullet use palette 3; $D4 (the Wily heart) is
     * drawn with both palette 1 and 2, so it is left as-is. */
    return (uint8_t)(k != 3u && k != 4u && k != 14u);
}

/* MM1's special blocks: rectangles laid over the map that collide before
 * the tiles do (MM1 home/special_blockset.asm) -- Guts blocks (type 2),
 * doors (3), plain solids (1); type 4 is a removed block.  A converted bank
 * carries them verbatim at $B100: count, then count x {type, screen, x1, y1,
 * x2, y2}, sorted by screen.  x2 or y2 of 0 means "to 255". */
#define MM1_SPECIAL_BLOCKS_OFFSET 0x3100u

/* The type of the special block covering (screen:x, y) in bank `zb`, or 0. */
static inline uint8_t mm1_special_block_at(const uint8_t *zb, uint8_t screen,
                                           uint8_t x, uint8_t y)
{
    const uint8_t *t = &zb[MM1_SPECIAL_BLOCKS_OFFSET];
    unsigned n = t[0], i;
    for (i = 0u; i < n && i < 42u; ++i) {
        const uint8_t *r = &t[1u + i * 6u];
        if (r[0] == 0u) { continue; }
        if (r[1] > screen) { break; }
        if (r[1] != screen) { continue; }
        if (x < r[2] || (r[4] != 0u && x >= r[4])) { continue; }
        if (y < r[3] || (r[5] != 0u && y >= r[5])) { continue; }
        return r[0];
    }
    return 0u;
}

/* The port weapon bank (M5): a 16 KB bank the host serves as a virtual PRG
 * bank, built from mm1.nes at load time, holding what MM2's weapon menu
 * streams for the MM1 weapons (port ids 12-18):
 *   CPU page $80 + (w-1), w = 1..7   MM1 weapon w's sprite page: MM1 tiles
 *                                     $E0-$EF (PPU $0E00), which the port
 *                                     draws as MM2 tiles $90-$9F; pixels
 *                                     palette-rotated (MM1's sprite palettes
 *                                     0/1 hold MM2's colours one slot over).
 *                                     Super Arm's is Cut Man's Guts-block page.
 *   CPU page $88, bytes $20-$3F       the menu glyphs I and G (MM1's menu
 *                                     font), for tiles $12/$13 on the third
 *                                     menu page: LC760 chunk 9 with y = $87. */
#define MM1_WPN_PAGE(w)       (0x80u + (unsigned)(w) - 1u)
#define MM1_WPN_GLYPH_YBASE   0x87u
int mm1_build_weapon_bank(const uint8_t *mm1_prg, uint8_t *out, char *err, size_t err_len);

/* Stage summary the host logs and tests check. */
typedef struct Mm1StageInfo {
    uint8_t screens;          /* pages 0..screens-1 are written */
    uint8_t segments;         /* scroll segments in the robot half */
    uint8_t boss_page;        /* page of the final (no-link) segment */
    uint8_t first_page;       /* the stage's first screen (a Wily stage's
                                 carry on from its robot stage's)        */
    uint8_t first_seg;        /* and scroll segment                      */
    uint8_t checkpoint_page[3];
} Mm1StageInfo;

/* Convert MM1 stage `stage` (0 Cut .. 5 Guts; Wily stages are not supported
 * yet) into `out` (16 KB).
 *   mm1_prg         the 8 x 16 KB PRG of mm1.nes
 *   mm1_vbank_base  the PRG bank number the host serves mm1.nes bank 0 at
 *                   (the CHR list points the engine there)
 *   self_bank       the PRG bank number `out` will be served at (sprite sets
 *                   point at the common sprite page inside it)
 *   mm2_zone_bank   the MM2 bank of the zone being stood in for: its sprite
 *                   CHR list, sprite palettes and sprite sets are kept
 *   cc47_pair       that zone's two $CC47 collision codes (for raw classes 2
 *                   and 3); MM1's per-stage classes are re-encoded onto them
 * Returns 0 on success; otherwise non-zero with a reason in err. */
int mm1_convert_stage(uint8_t stage,
                      const uint8_t *mm1_prg,
                      uint8_t mm1_vbank_base,
                      uint8_t self_bank,
                      const uint8_t *mm2_zone_bank,
                      const uint8_t cc47_pair[2],
                      uint8_t *out,
                      Mm1StageInfo *info,
                      char *err, size_t err_len);

#endif /* MM1_CONVERT_H */
