/* mm1_convert.c — build an MM2-format zone bank from a Mega Man 1 stage.
 * See mm1_convert.h and docs/MM1_PORT_PLAN.md (M1).
 *
 * MM1 addresses are those of the lsmmega/mm1 disassembly, whose code and stage
 * data match mm1.nes byte for byte.  Every stage bank (0-5) uses the same
 * layout at the same CPU addresses; the per-stage tables that are not in the
 * stage bank live in bank 5 or the fixed bank 7 ($C000). */

#include <stdio.h>
#include <string.h>

#include "core/mm1_convert.h"

/* ── MM1 addresses ─────────────────────────────────────────────────────────── */
/* In each stage bank. */
#define MM1_BLOCKSET        0x8000u  /* 192 x 4: 16x16 id | class<<6, TL BL TR BR */
#define MM1_BLOCK_COUNT     192u
#define MM1_ATTRIBUTES      0x8300u  /* 192: NES attribute byte per 32x32 block */
#define MM1_SCREEN_ID       0x8C00u  /* global screen -> mapset id ($FF unused) */
#define MM1_SCREEN_PTRS     0x8C30u  /* 32 little-endian mapset pointers */
#define MM1_SCROLL_SET      0x8C71u  /* count | $20 right / $40 down / $80 up */
#define MM1_PALETTE         0x8CA0u  /* 16 BG, 16 sprite, 16 alternate BG */
#define MM1_PALETTE_WILY    0x8CD0u  /*   the Wily half's (stages 6-9)         */
#define MM1_TILES_INIT      0x8D00u  /* count, count x (tiles_address, pages) */
#define MM1_TILES_INIT_WILY 0x8D20u
#define MM1_SPR_SET_INDEX   0x8D40u  /* [screen] = set * 11 */
#define MM1_SPR_SETS        0x8D80u  /* 11 B: 5 tiles_address pages ($0800-$0CFF),
                                        pal2 c1-3, pal3 c1-3 */
#define MM1_DOOR_TABLES     0x8F40u  /* 16x16 frames, attributes ($8F70), scripts ($8F80) */
/* Bank 6. */
#define MM1_OBJECT_SETS     0xA452u  /* word per stage -> {screen, x, y, id} */
/* Bank 6: engine/menu.asm @start_pressed's tables. */
#define MM1_WEAPON_TILES    0xB39Fu  /* [weapon 0-7] CPU page in bank 2          */
#define MM1_SUPER_ARM_PAGE  0xB2E1u  /* [stage] CPU page of the Guts-block tiles */
#define MM1_SUPER_ARM_BANK  0xB2ECu  /* [stage] its bank                         */
/* Bank 2: the explosion tiles $D6-$D9 (tiles_init's $0D00 page). */
#define MM1_EXPLOSION_TILES 0xB860u
/* Bank 2: MM1's sprite menu font, B E G I C F M P. */
#define MM1_MENU_FONT       0xAC00u
#define MM1_SPECIAL_BLOCKS  0x8E00u  /* count, count x {type, screen, x1, y1, x2, y2} */
#define MM1_SPECIAL_BLOCKS_WILY 0x8EA0u
#define MM1_DOOR_TABLES_LEN 0x00C0u
/* Bank 5. */
#define MM1_CKPT_SCROLL_IDX 0x93A0u  /* [ckpt*12 + stage] */
#define MM1_REFIGHT_BOSSES  0xBDE7u  /* [screen - $1D] Wily 4's refights      */
#define MM1_CKPT_LEFT       0x93FAu  /* [(ckpt-1)*12 + stage] first screen */
#define MM1_CKPT_RIGHT      0x9412u  /* [(ckpt-1)*12 + stage] last screen  */
#define MM1_NEXT_BOSS_SCREEN 0x9EF7u /* [stage] second door's screen, $FF none */
#define MM1_NOT_BOSS_SCREEN  0x9F02u /* [stage] first door's screen */
#define MM1_DOOR1_PALETTES   0x9F0Du /* [stage*16] BG palette past door 1 */
#define MM1_BG_PALETTE_ALT   0x8CC0u /* stage bank: the alternative BG palette */
#define MM1_BG_PALETTE_ALT_WILY 0x8CF0u
/* Bank 7 (fixed, $C000). */
#define MM1_CKPT_ROOM       0xC2EBu  /* [ckpt*12 + stage] respawn screen */
#define MM1_CKPT_Y          0xC51Au  /* [ckpt*12 + stage] landing Y ($x4) */
#define MM1_CKPT1_ACTIVE    0xC2D4u  /* [stage] checkpoint 1 from this screen on */
#define MM1_CKPT2_ACTIVE    0xC2E0u
#define MM1_CLASS_TYPES     0xCD46u  /* [stage*4 + class] */
#define MM1_DOOR_NOT_BOSS   0xD06Eu  /* [stage] script offset in $8F80 */
#define MM1_DOOR_NEXT_BOSS  0xD07Cu
#define MM1_DOOR_CLOSE      0xD087u

/* MM1 tile types (constants/tsa.asm). */
enum { T_BACKGROUND, T_BLOCK, T_LADDER, T_SPIKE, T_ICE, T_WATER };

/* ── MM2 zone-bank layout (offsets from $8000) ─────────────────────────────── */
#define Z_TSA        0x0000u
#define Z_ATTR       0x0400u
#define Z_MAPSET     0x0500u
#define Z_MAPSET_END 0x2F00u   /* $AF00: pages end below the boss-room pages */
#define Z_COMMON_PAGE 0x3200u  /* $B200: synthesized MM1 common sprite page */
#define Z_SCROLL     0x3400u
#define Z_SCROLL_MAX 44u
#define Z_SPRSETS    0x342Cu   /* $B42C-$B5FF: sprite-set index + sets */
#define Z_OBJECTS    0x3600u   /* $B600-$BAFF: enemy and item lists */
#define Z_CKPT       0x3B00u   /* 11 rows x 6 */
#define Z_CHR_ROBOT  0x3C00u
#define Z_CHR_WILY   0x3D00u
#define Z_PAL_ROBOT  0x3E00u
#define Z_PAL_WILY   0x3F00u
#define Z_PAL_LEN    98u

enum { CK_Y, CK_PAGE, CK_ENEMY, CK_ITEM, CK_LHI, CK_LLO, CK_RHI, CK_RLO,
       CK_SEG, CK_FIRST, CK_LAST };

typedef struct {
    const uint8_t *prg;
    uint16_t       tiles_init;   /* MM1_TILES_INIT or the Wily half's list */
    char          *err;
    size_t         err_len;
} Ctx;

static int fail(Ctx *c, const char *msg)
{
    if (c->err != NULL && c->err_len > 0u) { snprintf(c->err, c->err_len, "%s", msg); }
    return 1;
}

/* One byte of MM1 PRG: banks 0-6 at $8000, bank 7 at $C000. */
static uint8_t rd(const Ctx *c, uint8_t bank, uint16_t cpu)
{
    uint16_t base = (bank == 7u) ? 0xC000u : 0x8000u;
    return c->prg[(size_t)bank * MM1_BANK_SIZE + (uint16_t)(cpu - base)];
}

/* MM1 tile type -> the MM2 collision code that means the same thing. */
static int mm2_code_for(uint8_t type)
{
    switch (type) {
    case T_BACKGROUND: return 0;
    case T_BLOCK:      return 1;
    case T_LADDER:     return 2;
    case T_SPIKE:      return 3;
    case T_WATER:      return 4;
    case T_ICE:        return 7;
    default:           return 0;  /* Fire Man's $06 matches no MM1 case: background */
    }
}

/* Copy CHR-list descriptors {page_hi, pages, bank} from an MM2 list until
 * `pages` pages are covered.  Returns the number of descriptors written, or
 * -1 if the list does not split exactly there. */
static int copy_mm2_chr_prefix(const uint8_t *list, unsigned pages,
                               uint8_t *dst)
{
    unsigned n = list[0], i, total = 0u;
    int written = 0;
    for (i = 0u; i < n && total < pages; ++i) {
        const uint8_t *d = &list[1u + i * 3u];
        memcpy(&dst[written * 3], d, 3u);
        written++;
        total += d[1];
    }
    return (total == pages) ? written : -1;
}

/* The 16 bytes of the tile tiles_init streams to PPU address `ppu` (pattern
 * tables $0000-$1FFF), or NULL. */
static const uint8_t *mm1_tile_source(const Ctx *c, uint8_t bank, unsigned ppu)
{
    unsigned cnt = rd(c, bank, c->tiles_init), i, at = 0u;
    for (i = 0u; i < cnt; ++i) {
        uint8_t a  = rd(c, bank, (uint16_t)(c->tiles_init + 1u + i * 2u));
        uint8_t np = rd(c, bank, (uint16_t)(c->tiles_init + 2u + i * 2u));
        if (ppu >= at && ppu < at + np * 0x100u) {
            return &c->prg[(size_t)(a & 3u) * MM1_BANK_SIZE +
                           (size_t)(a >> 2) * 0x100u + (ppu - at)];
        }
        at += np * 0x100u;
    }
    return NULL;
}

/* The synthesized MM1 "common" sprite page (MM2 tiles $F0-$FF; see
 * MM1_SPR_REMAP in mm1_convert.h): the always-loaded MM1 sprite tiles that
 * MM1's enemy draw path uses -- 1-up, capsules, score ball, explosion, enemy
 * bullet.  MM1's sprite palettes 0/1 hold MM2's SP0/SP1 colours rotated one
 * slot (MM1 c1,c2,c3 = MM2 c2,c3,c1), so tiles drawn with those palettes have
 * their pixel values rotated to match; tiles drawn with palette 2/3 are kept. */
/* One tile into a synthesized page, its pixels palette-rotated if `rot`. */
static void put_tile(uint8_t *dst, const uint8_t *src, uint8_t rot)
{
    static const uint8_t k_rot[4] = { 0u, 2u, 3u, 1u };
    unsigned r, b;
    for (r = 0u; r < 8u; ++r) {
        uint8_t lo = 0u, hi = 0u;
        for (b = 0u; b < 8u; ++b) {
            uint8_t v = (uint8_t)(((src[r] >> (7u - b)) & 1u) |
                                  (((src[r + 8u] >> (7u - b)) & 1u) << 1));
            if (rot) { v = k_rot[v]; }
            lo = (uint8_t)(lo | ((v & 1u) << (7u - b)));
            hi = (uint8_t)(hi | (((v >> 1) & 1u) << (7u - b)));
        }
        dst[r] = lo;
        dst[8u + r] = hi;
    }
}

/* The boss room's two synthesized pages (mm1_convert.h).  `set_page4` is the
 * MM1 boss set's fifth page (its tiles $C0-$CF). */
static int build_boss_pages(const Ctx *c, uint8_t bank, uint8_t stage, const uint8_t *set_page4,
                            uint8_t *page4, uint8_t *common)
{
    unsigned k;
    memset(page4, 0, 0x100u);
    memset(common, 0, 0x100u);
    for (k = 0u; k < 16u; ++k) {
        uint8_t t = mm1_boss_page4_source_st(stage, k), rot;
        const uint8_t *src;
        if (t != 0u) {
            src = (t >= 0xC0u && t <= 0xCFu) ? &set_page4[(t - 0xC0u) * 16u]
                                             : mm1_tile_source(c, bank, (unsigned)t * 16u);
            if (src == NULL) { return 1; }
            /* Drawn with palette 2/3 as they are; palette 0/1 ones rotated. */
            put_tile(&page4[k * 16u], src, mm1_boss_page4_rotate(stage, k));
        }
        t = mm1_boss_common_source_st(stage, k);
        if (t == 0u) { continue; }
        src = mm1_tile_source(c, bank, (unsigned)t * 16u);
        if (src == NULL) { return 1; }
        /* $74-$7B are drawn with palette 1; the rest as the common page,
         * but for Guts Man's stage's fragment ($FF, palette 3 there). */
        rot = (uint8_t)(k < 8u || mm1_common_tile_rotate(k));
        if (stage == 5u && k == 8u) { rot = 0u; }
        put_tile(&common[k * 16u], src, rot);
    }
    return 0;
}

static int build_common_page(const Ctx *c, uint8_t bank, uint8_t *page)
{
    static const uint8_t k_rot[4] = { 0u, 2u, 3u, 1u };
    unsigned k;
    memset(page, 0, 0x100u);
    for (k = 0u; k < 16u; ++k) {
        uint8_t mm1 = mm1_common_tile_source(k), flags = mm1_common_tile_rotate(k);
        const uint8_t *src;
        unsigned r, b;
        if (mm1 == 0u) { continue; }
        src = mm1_tile_source(c, bank, (unsigned)mm1 * 16u);
        if (src == NULL) { return 1; }
        for (r = 0u; r < 8u; ++r) {
            uint8_t lo = 0u, hi = 0u;
            for (b = 0u; b < 8u; ++b) {
                uint8_t v = (uint8_t)(((src[r] >> (7u - b)) & 1u) |
                                      (((src[r + 8u] >> (7u - b)) & 1u) << 1));
                if (flags) { v = k_rot[v]; }
                lo = (uint8_t)(lo | ((v & 1u) << (7u - b)));
                hi = (uint8_t)(hi | (((v >> 1) & 1u) << (7u - b)));
            }
            page[k * 16u + r] = lo;
            page[k * 16u + 8u + r] = hi;
        }
    }
    return 0;
}

/* The first tile of the stage's background pattern table ($1000-$1FFF, from
 * tiles_init) that is solid colour 0 -- black in every MM1 stage, whose
 * palettes all start with $0F.  $FF if there is none. */
static uint8_t find_blank_bg_tile(const Ctx *c, uint8_t bank)
{
    unsigned cnt = rd(c, bank, c->tiles_init), i, ppu = 0u;
    for (i = 0u; i < cnt; ++i) {
        uint8_t  a  = rd(c, bank, (uint16_t)(c->tiles_init + 1u + i * 2u));
        uint8_t  np = rd(c, bank, (uint16_t)(c->tiles_init + 2u + i * 2u));
        const uint8_t *src = &c->prg[(size_t)(a & 3u) * MM1_BANK_SIZE + (size_t)(a >> 2) * 0x100u];
        unsigned t;
        for (t = 0u; t < np * 16u; ++t) {
            unsigned dst = ppu + t * 16u, b;
            int blank = 1;
            if (dst < 0x1000u) { continue; }
            for (b = 0u; b < 16u; ++b) { if (src[t * 16u + b] != 0u) { blank = 0; break; } }
            if (blank) { return (uint8_t)((dst - 0x1000u) / 16u); }
        }
        ppu += np * 0x100u;
    }
    return 0xFFu;
}

/* The Robot Master a Wily stage's room on `page` refights ($3B's rule,
 * engine/enemies.asm _enemies_3b: Wily 2's $1C Cut, else Elec; Wily 4's
 * $1D-$20 from 5:BDE7), or $FF.  Only rooms with a $3B record. */
static uint8_t refight_boss(const Ctx *c, uint8_t stage, unsigned page)
{
    uint16_t r = (uint16_t)(rd(c, 6u, (uint16_t)(MM1_OBJECT_SETS + stage * 2u)) |
                            (rd(c, 6u, (uint16_t)(MM1_OBJECT_SETS + stage * 2u + 1u)) << 8));
    unsigned i;
    if (stage != 7u && stage != 9u) { return 0xFFu; }
    for (i = 0u; i < 256u; ++i, r = (uint16_t)(r + 4u)) {
        uint8_t sc = rd(c, 6u, r);
        if (sc == 0xFFu) { break; }
        if (sc == page && rd(c, 6u, (uint16_t)(r + 3u)) == 0x3Bu) {
            if (stage == 7u) { return (page == 0x1Cu) ? 0u : 4u; }
            return rd(c, 5u, (uint16_t)(MM1_REFIGHT_BOSSES + page - 0x1Du));
        }
    }
    return 0xFFu;
}

/* A boss room's MM2 sprite set: MM1 set `set`'s pages 0-3, then the boss's
 * synthesized page 4 and boss common page (build_boss_pages) at p4/cm. */
static int emit_boss_set(const Ctx *c, uint8_t bank, uint8_t boss, uint8_t set,
                         uint16_t p4, uint16_t cm, uint8_t vbase, uint8_t self,
                         uint8_t *d, uint8_t *out)
{
    uint16_t src = (uint16_t)(MM1_SPR_SETS + set * 11u);
    uint8_t  a4  = rd(c, bank, (uint16_t)(src + 4u));
    unsigned p, t, rot = 0u;
    if (build_boss_pages(c, bank, boss,
                         &c->prg[(size_t)(a4 & 3u) * MM1_BANK_SIZE + (size_t)(a4 >> 2) * 0x100u],
                         &out[p4], &out[cm]) != 0) {
        return 1;
    }
    for (t = 0x80u; t < 0xC0u; ++t) { rot |= mm1_boss_set_rotate(boss, (uint8_t)t); }
    for (p = 0u; p < 4u; ++p) {
        uint8_t a = rd(c, bank, (uint16_t)(src + p));
        const uint8_t *pg = &c->prg[(size_t)(a & 3u) * MM1_BANK_SIZE + (size_t)(a >> 2) * 0x100u];
        if (rot) {                     /* the page, with its palette-1 tiles rotated */
            uint16_t at = (uint16_t)(MM1_BOSS_SET_PAGES_OFFSET + p * 0x100u);
            for (t = 0u; t < 16u; ++t) {
                put_tile(&out[at + t * 16u], &pg[t * 16u],
                         mm1_boss_set_rotate(boss, (uint8_t)(0x80u + p * 16u + t)));
            }
            d[p * 2u]      = (uint8_t)(0x80u + (at >> 8));
            d[p * 2u + 1u] = self;
            continue;
        }
        d[p * 2u]      = (uint8_t)(0x80u + (a >> 2));
        d[p * 2u + 1u] = (uint8_t)(vbase + (a & 3u));
    }
    d[8]  = (uint8_t)(0x80u + (p4 >> 8));
    d[9]  = self;
    d[10] = (uint8_t)(0x80u + (cm >> 8));
    d[11] = self;
    for (p = 0u; p < 6u; ++p) { d[12u + p] = rd(c, bank, (uint16_t)(src + 5u + p)); }
    return 0;
}

int mm1_convert_stage(uint8_t stage,
                      const uint8_t *mm1_prg,
                      uint8_t mm1_vbank_base,
                      uint8_t self_bank,
                      const uint8_t *mm2_zone_bank,
                      const uint8_t cc47_pair[2],
                      uint8_t *out,
                      Mm1StageInfo *info,
                      char *err, size_t err_len)
{
    Ctx      c;
    uint8_t  bank, idx, page, seg_count = 0u, boss_page = 0u, pages, first_seg, first_page;
    uint8_t  wily = (uint8_t)(stage >= 6u);
    uint8_t  raw_for_code[8], cc47_own[2] = { 0u, 0u }, cc47_override = 0u;
    unsigned i, k;
    uint8_t  ck_page[3];

    c.prg = mm1_prg; c.err = err; c.err_len = err_len;
    if (mm1_prg == NULL || mm2_zone_bank == NULL || cc47_pair == NULL || out == NULL) {
        return fail(&c, "mm1_convert_stage: NULL argument");
    }
    if (stage >= 10u) { return fail(&c, "MM1 stages 10/11 (game over, ending) do not convert"); }
    /* _bankswitch_stage: a Wily stage is the second half of the bank of the
     * robot stage six before it; only its palette, BG CHR list and special
     * blocks have their own copies (M8). */
    bank = wily ? (uint8_t)(stage - 6u) : stage;
    c.tiles_init = wily ? MM1_TILES_INIT_WILY : MM1_TILES_INIT;

    memset(out, 0xFF, MM1_BANK_SIZE);

    /* ── Collision classes ──────────────────────────────────────────────────
     * MM1 remaps all four classes per stage; MM2 fixes 0 = air and 1 = solid
     * and remaps 2/3 per zone through $CC47.  Re-encode each MM1 class onto
     * the raw MM2 class that produces the same collision code in this zone. */
    memset(raw_for_code, 0xFF, sizeof raw_for_code);
    raw_for_code[0] = 0u;
    raw_for_code[1] = 1u;
    for (k = 0u; k < 2u; ++k) {
        if (cc47_pair[k] < 8u && raw_for_code[cc47_pair[k]] == 0xFFu) {
            raw_for_code[cc47_pair[k]] = (uint8_t)(2u + k);
        }
    }
    {
        uint8_t class_raw[4];
        for (k = 0u; k < 4u; ++k) {
            int code = mm2_code_for(rd(&c, 7u, (uint16_t)(MM1_CLASS_TYPES + stage * 4u + k)));
            if (raw_for_code[code] == 0xFFu) { break; }
        }
        if (k < 4u) {
            /* The zone's pair cannot express this stage (Ice: ice and
             * water): the stage's own special codes, in class order, on raw
             * 2 and 3, and the port block says so (s_lcbc3_tile reads it). */
            uint8_t n = 0u;
            memset(raw_for_code, 0xFF, sizeof raw_for_code);
            raw_for_code[0] = 0u;
            raw_for_code[1] = 1u;
            for (k = 0u; k < 4u; ++k) {
                int code = mm2_code_for(rd(&c, 7u, (uint16_t)(MM1_CLASS_TYPES + stage * 4u + k)));
                if (raw_for_code[code] != 0xFFu) { continue; }
                if (n == 2u) { return fail(&c, "an MM1 stage needs more than two special collision codes"); }
                raw_for_code[code] = (uint8_t)(2u + n);
                cc47_own[n++] = (uint8_t)code;
            }
            cc47_override = 1u;
        }
        for (k = 0u; k < 4u; ++k) {
            int code = mm2_code_for(rd(&c, 7u, (uint16_t)(MM1_CLASS_TYPES + stage * 4u + k)));
            class_raw[k] = raw_for_code[code];
        }
        /* $8000: 32x32 blocks, same quadrant order and 16x16 encoding. */
        for (i = 0u; i < 256u * 4u; ++i) {
            uint8_t q = 0u;
            if (i < MM1_BLOCK_COUNT * 4u) {
                q = rd(&c, bank, (uint16_t)(MM1_BLOCKSET + i));
                q = (uint8_t)((q & 0x3Fu) | (uint8_t)(class_raw[q >> 6] << 6));
            }
            out[Z_TSA + i] = q;
        }
    }
    /* $8400: one attribute byte per block, as in MM1. */
    for (i = 0u; i < 256u; ++i) {
        out[Z_ATTR + i] = (i < MM1_BLOCK_COUNT)
                        ? rd(&c, bank, (uint16_t)(MM1_ATTRIBUTES + i)) : 0u;
    }

    /* ── Scroll path ────────────────────────────────────────────────────────
     * Same encoding and the same semantics in both games: a segment is
     * count+1 screens, the link bits say how its LAST screen leads on, and
     * screens are numbered cumulatively.  Copied from segment 0 up to and
     * including the stage's final no-link (boss) segment: a Wily stage keeps
     * MM1's own screen and segment numbers, which carry on from the robot
     * stage in the same bank (every screen-keyed table and code constant
     * uses them), and starts where MM1's checkpoint 0 says. */
    first_seg  = rd(&c, 5u, (uint16_t)(MM1_CKPT_SCROLL_IDX + stage));
    first_page = rd(&c, 7u, (uint16_t)(MM1_CKPT_ROOM + stage));
    idx = 0u;
    page = 0u;
    for (;;) {
        uint8_t b = rd(&c, bank, (uint16_t)(MM1_SCROLL_SET + idx));
        if (seg_count >= Z_SCROLL_MAX) { return fail(&c, "scroll path longer than 44 segments"); }
        if (idx == first_seg && page != first_page) {
            return fail(&c, "the stage's first segment does not start on its first screen");
        }
        out[Z_SCROLL + seg_count++] = b;
        if ((b & 0xE0u) == 0u && idx >= first_seg) {
            boss_page = page;  page = (uint8_t)(page + (b & 0x1Fu) + 1u);
            break;
        }
        page = (uint8_t)(page + (b & 0x1Fu) + 1u);
        idx++;
    }
    pages = page;

    /* ── Screens ────────────────────────────────────────────────────────────
     * MM2's page number IS the mapset index; MM1 goes through stage_screen_id.
     * Expand it: page p gets its own copy of mapset[screen_id[p]]. */
    if ((unsigned)Z_MAPSET + ((unsigned)pages + wily) * 64u >
        (wily ? MM1_REFIGHT_PAGES_OFFSET : Z_MAPSET_END)) {
        return fail(&c, "too many screens for the $8500-$AEFF mapset space");
    }
    for (page = 0u; page < (uint8_t)(pages + wily); ++page) {
        uint8_t  sid = rd(&c, bank, (uint16_t)(MM1_SCREEN_ID + page));
        uint16_t ptr;
        if (sid >= 32u && (page >= first_page || !wily) && page < pages) {
            return fail(&c, "screen with no mapset on the scroll path");
        }
        if (sid >= 32u) {                  /* off the path (MM1 draws boss + 1) */
            memset(&out[Z_MAPSET + (unsigned)page * 64u], 0, 64u);
            continue;
        }
        ptr = (uint16_t)(rd(&c, bank, (uint16_t)(MM1_SCREEN_PTRS + sid * 2u)) |
                         (rd(&c, bank, (uint16_t)(MM1_SCREEN_PTRS + sid * 2u + 1u)) << 8));
        if (ptr < 0x8000u || ptr > 0xBFC0u) { return fail(&c, "mapset pointer outside the bank"); }
        for (i = 0u; i < 64u; ++i) {
            out[Z_MAPSET + (unsigned)page * 64u + i] = rd(&c, bank, (uint16_t)(ptr + i));
        }
    }

    /* ── Sprite sets.  MM1 loads 5 enemy CHR pages ($0800-$0CFF, tiles $80-$CF)
     * and two sprite palettes per screen; MM2 streams 6 pages ($0A00-$0FFF,
     * tiles $A0-$FF) and the same two palettes per scroll segment.  Each MM1
     * set used becomes an MM2 set: its 5 pages at tiles $A0-$EF (MM1 tile +
     * $20), then the synthesized common page (tiles $F0-$FF) from this bank.
     * The zone's own sets are kept below them.  The boss segment gets its own
     * set (build_boss_pages) where the port runs the MM1 boss (Cut Man). */
    memcpy(&out[Z_SPRSETS], &mm2_zone_bank[Z_SPRSETS], 0x3600u - Z_SPRSETS);
    if (build_common_page(&c, bank, &out[Z_COMMON_PAGE]) != 0) {
        return fail(&c, "an MM1 common sprite tile is not in tiles_init");
    }
    {
        uint8_t  mm1_to_mm2[16];
        unsigned next = 0u, first = first_page, s, n_refight = 0u;
        uint8_t  rb;
        memset(mm1_to_mm2, 0xFF, sizeof mm1_to_mm2);
        /* First free set offset: after the highest one the zone uses -- or
         * from 0 when the port runs this stage's boss (M8): no MM2 set is
         * then drawn in it, and Wily 4 needs the room. */
        if (!mm1_boss_converted(stage)) {
            for (i = 0u; i < 44u; ++i) {
                uint8_t v = mm2_zone_bank[Z_SPRSETS + i];
                if (v != 0xFFu && v + 18u > next) { next = v + 18u; }
            }
        }
        for (s = first_seg; s < seg_count; ++s) {
            uint8_t b = out[Z_SCROLL + s], set, off;
            set = (uint8_t)(rd(&c, bank, (uint16_t)(MM1_SPR_SET_INDEX + first)) / 11u);
            if (set >= 16u) { return fail(&c, "sprite set index out of range"); }
            if (s == seg_count - 1u && !mm1_boss_converted(stage)) {
                /* A boss the port does not run yet: MM2's zone boss stands
                 * in, with its own set. */
                out[Z_SPRSETS + s] = mm2_zone_bank[Z_SPRSETS + 6u];
                break;
            }
            rb = (s == seg_count - 1u) ? stage : refight_boss(&c, stage, first);
            if (rb != 0xFFu) {           /* a boss room, or a refight's (M8) */
                uint16_t p4 = MM1_BOSS_PAGE4_OFFSET, cm = MM1_BOSS_COMMON_OFFSET;
                if (s != seg_count - 1u) {
                    p4 = (uint16_t)(MM1_REFIGHT_PAGES_OFFSET + n_refight * 0x200u + 0x100u);
                    cm = (uint16_t)(MM1_REFIGHT_PAGES_OFFSET + n_refight * 0x200u);
                    if (++n_refight > MM1_REFIGHT_MAX) { return fail(&c, "too many refight rooms"); }
                }
                if (next + 18u > 0xF5u) { return fail(&c, "more sprite sets than MM2 can index"); }
                if (emit_boss_set(&c, bank, rb, set, p4, cm, mm1_vbank_base, self_bank,
                                  &out[Z_SPRSETS + 0x34u + next], out) != 0) {
                    return fail(&c, "a boss-room sprite tile is not in tiles_init");
                }
                out[Z_SPRSETS + s] = (uint8_t)next;
                next += 18u;
                if (s == seg_count - 1u) { break; }
                first += (b & 0x1Fu) + 1u;
                continue;
            }
            if (mm1_to_mm2[set] == 0xFFu) {
                uint16_t src = (uint16_t)(MM1_SPR_SETS + set * 11u);
                uint8_t *d;
                unsigned p;
                if (next + 18u > 0xF5u) { return fail(&c, "more sprite sets than MM2 can index"); }
                d = &out[Z_SPRSETS + 0x34u + next];            /* $B460 + offset */
                for (p = 0u; p < 5u; ++p) {
                    uint8_t a = rd(&c, bank, (uint16_t)(src + p));
                    d[p * 2u]      = (uint8_t)(0x80u + (a >> 2));
                    d[p * 2u + 1u] = (uint8_t)(mm1_vbank_base + (a & 3u));
                }
                d[10] = (uint8_t)(0x80u + (Z_COMMON_PAGE >> 8));
                d[11] = self_bank;
                for (p = 0u; p < 6u; ++p) { d[12u + p] = rd(&c, bank, (uint16_t)(src + 5u + p)); }
                mm1_to_mm2[set] = (uint8_t)next;
                next += 18u;
            }
            off = mm1_to_mm2[set];
            out[Z_SPRSETS + s] = off;
            first += (b & 0x1Fu) + 1u;
        }
    }

    /* ── Enemy and item lists: empty (page $FF terminates at entry 0). */
    memset(&out[Z_OBJECTS], 0xFF, 0x3B00u - Z_OBJECTS);

    /* ── Checkpoints: MM1's three, in the robot rows 0-2.  A checkpoint's
     * screens come from MM1's own bounds (5:93FA/9412): Wily 3 respawns on
     * the last screen of its long corridor. */
    for (k = 0u; k < 6u; ++k) {
        unsigned src = (k < 3u) ? k : 0u;
        uint8_t  p   = rd(&c, 7u, (uint16_t)(MM1_CKPT_ROOM + src * 12u + stage));
        uint8_t  sg  = rd(&c, 5u, (uint16_t)(MM1_CKPT_SCROLL_IDX + src * 12u + stage));
        uint8_t  y   = rd(&c, 7u, (uint16_t)(MM1_CKPT_Y + src * 12u + stage));
        uint16_t l   = (uint16_t)(0x8500u + (unsigned)p * 0x40u - 0x20u);
        uint16_t r   = (uint16_t)(0x8500u + ((unsigned)p + 1u) * 0x40u + 0x20u);
        if (sg >= seg_count || p >= pages) { return fail(&c, "checkpoint off the scroll path"); }
        if ((y & 0x0Fu) != 4u) { return fail(&c, "checkpoint landing Y is not of the form $x4"); }
        if (k < 3u) { ck_page[k] = p; }
        out[Z_CKPT + CK_Y     * 6u + k] = y;
        /* Rows 3-5 are the Wily half: page $FF keeps a death from ever
         * re-assigning into them (as MM2's Metal and Crash banks do). */
        out[Z_CKPT + CK_PAGE  * 6u + k] = (k < 3u) ? p : 0xFFu;
        out[Z_CKPT + CK_ENEMY * 6u + k] = 0u;
        out[Z_CKPT + CK_ITEM  * 6u + k] = 0u;
        out[Z_CKPT + CK_LHI   * 6u + k] = (uint8_t)(l >> 8);
        out[Z_CKPT + CK_LLO   * 6u + k] = (uint8_t)l;
        out[Z_CKPT + CK_RHI   * 6u + k] = (uint8_t)(r >> 8);
        out[Z_CKPT + CK_RLO   * 6u + k] = (uint8_t)r;
        out[Z_CKPT + CK_SEG   * 6u + k] = sg;
        out[Z_CKPT + CK_FIRST * 6u + k] = (k == 0u || k >= 3u) ? p
            : rd(&c, 5u, (uint16_t)(MM1_CKPT_LEFT + (k - 1u) * 12u + stage));
        out[Z_CKPT + CK_LAST  * 6u + k] = (k == 0u || k >= 3u)
            ? (uint8_t)(p + (out[Z_SCROLL + sg] & 0x1Fu))
            : rd(&c, 5u, (uint16_t)(MM1_CKPT_RIGHT + (k - 1u) * 12u + stage));
    }

    /* ── CHR list: pattern table $0000-$0FFF (Mega Man, HUD, sprite sets) from
     * the MM2 zone; $1000-$1FFF (background) from MM1's tiles_init, whose
     * pieces stream to PPU $0000 onward just as MM2's do. */
    {
        uint8_t  *dst = &out[Z_CHR_ROBOT];
        int       n   = copy_mm2_chr_prefix(&mm2_zone_bank[Z_CHR_ROBOT], 16u, &dst[1]);
        unsigned  cnt = rd(&c, bank, c.tiles_init);
        unsigned  ppu = 0u, bg_pages = 0u;
        if (n < 0) { return fail(&c, "MM2 zone's CHR list does not split at $1000"); }
        for (i = 0u; i < cnt; ++i) {
            uint8_t  a    = rd(&c, bank, (uint16_t)(c.tiles_init + 1u + i * 2u));
            uint8_t  np   = rd(&c, bank, (uint16_t)(c.tiles_init + 2u + i * 2u));
            unsigned skip = 0u;
            if (ppu + np * 0x100u <= 0x1000u) { ppu += np * 0x100u; continue; }
            if (ppu < 0x1000u) { skip = (0x1000u - ppu) / 0x100u; }
            /* tiles_address: bank = a & 3, CPU page = $80 + (a >> 2). */
            dst[1u + (unsigned)n * 3u + 0u] = (uint8_t)(0x80u + (a >> 2) + skip);
            dst[1u + (unsigned)n * 3u + 1u] = (uint8_t)(np - skip);
            dst[1u + (unsigned)n * 3u + 2u] = (uint8_t)(mm1_vbank_base + (a & 3u));
            n++;
            bg_pages += np - skip;
            ppu += np * 0x100u;
        }
        if (bg_pages != 16u) { return fail(&c, "MM1 tiles_init does not fill $1000-$1FFF"); }
        dst[0] = (uint8_t)n;
        memcpy(&out[Z_CHR_WILY], dst, 1u + (unsigned)n * 3u);
    }

    /* ── Palette block: MM1's background palettes, the zone's sprite palettes
     * (Mega Man and the HUD), no animation (MM1 stages never cycle). */
    {
        uint8_t *p = &out[Z_PAL_ROBOT];
        p[0] = 0u;      /* animation frames */
        p[1] = 0u;      /* animation speed  */
        for (i = 0u; i < 16u; ++i) {
            p[2u + i] = rd(&c, bank, (uint16_t)((wily ? MM1_PALETTE_WILY : MM1_PALETTE) + i));
        }
        memcpy(&p[18], &mm2_zone_bank[Z_PAL_ROBOT + 18u], 16u);
        for (k = 0u; k < 4u; ++k) { memcpy(&p[34u + k * 16u], &p[2], 16u); }
        memcpy(&out[Z_PAL_WILY], p, Z_PAL_LEN);
    }

    /* ── Special blocks ($B100): MM1's collision rectangles over the map
     * (MM1_SPECIAL_BLOCKS_OFFSET in mm1_convert.h), verbatim. */
    {
        uint16_t sb  = wily ? MM1_SPECIAL_BLOCKS_WILY : MM1_SPECIAL_BLOCKS;
        unsigned cnt = rd(&c, bank, sb);
        if (1u + cnt * 6u > 0x100u) { return fail(&c, "too many special blocks"); }
        for (i = 0u; i < 1u + cnt * 6u; ++i) {
            out[MM1_SPECIAL_BLOCKS_OFFSET + i] = rd(&c, bank, (uint16_t)(sb + i));
        }
    }

    /* ── Port block ($B300): what the MM2 door/boss code reads in place of its
     * zone-keyed tables while this bank stands in (mm2_zone_port_block).
     * MM1 draws its own doors -- 32x32 blocks from scripted frames -- so the
     * door tables are carried whole. */
    {
        uint8_t *pb = &out[MM1_PB_OFFSET];
        memset(pb, 0, MM1_PB_LEN);
        pb[MM1_PB_MAGIC]        = MM1_PB_MAGIC_VALUE;
        pb[MM1_PB_BOSS_PAGE]    = boss_page;
        /* The door-1 tables have six entries: no Wily stage has a door 1. */
        pb[MM1_PB_DOOR1_PAGE]   = wily ? 0xFFu : rd(&c, 5u, (uint16_t)(MM1_NOT_BOSS_SCREEN + stage));
        pb[MM1_PB_DOOR2_PAGE]   = rd(&c, 5u, (uint16_t)(MM1_NEXT_BOSS_SCREEN + stage));
        pb[MM1_PB_DOOR1_SCRIPT] = wily ? 0u : rd(&c, 7u, (uint16_t)(MM1_DOOR_NOT_BOSS + stage));
        pb[MM1_PB_DOOR2_SCRIPT] = rd(&c, 7u, (uint16_t)(MM1_DOOR_NEXT_BOSS + stage));
        pb[MM1_PB_CLOSE_SCRIPT] = rd(&c, 7u, (uint16_t)(MM1_DOOR_CLOSE + stage));
        pb[MM1_PB_MM1_STAGE]    = (uint8_t)(stage + 1u);
        pb[MM1_PB_BLANK_TILE]   = find_blank_bg_tile(&c, bank);
        pb[MM1_PB_CC47]         = cc47_own[0];
        pb[MM1_PB_CC47 + 1u]    = cc47_own[1];
        pb[MM1_PB_CC47_ON]      = cc47_override;
        pb[MM1_PB_DOOR1_PAL_ON] = (uint8_t)!wily;
        pb[MM1_PB_NO_CLOSE]     = (uint8_t)(stage == 9u);   /* _close_door_is_wily_4 */
        pb[MM1_PB_CKPT_ACTIVE]      = rd(&c, 7u, (uint16_t)(MM1_CKPT1_ACTIVE + stage));
        pb[MM1_PB_CKPT_ACTIVE + 1u] = rd(&c, 7u, (uint16_t)(MM1_CKPT2_ACTIVE + stage));
        for (i = 0u; i < 16u; ++i) {
            if (!wily) {
                pb[MM1_PB_DOOR1_PAL + i] = rd(&c, 5u, (uint16_t)(MM1_DOOR1_PALETTES + stage * 16u + i));
            }
            pb[MM1_PB_BOSS_PAL + i] = rd(&c, bank, (uint16_t)((wily ? MM1_BG_PALETTE_ALT_WILY
                                                                     : MM1_BG_PALETTE_ALT) + i));
        }
        for (i = 0u; i < MM1_DOOR_TABLES_LEN; ++i) {
            pb[MM1_PB_DOORS + i] = rd(&c, bank, (uint16_t)(MM1_DOOR_TABLES + i));
        }
    }

    if (info != NULL) {
        info->screens   = pages;
        info->segments  = seg_count;
        info->boss_page = boss_page;
        info->first_page = first_page;
        info->first_seg  = first_seg;
        memcpy(info->checkpoint_page, ck_page, 3u);
    }
    return 0;
}

/* ── The port weapon bank (mm1_convert.h) ──────────────────────────────── */
int mm1_build_weapon_bank(const uint8_t *mm1_prg, uint8_t *out, char *err, size_t err_len)
{
    Ctx c;
    unsigned w, k;
    c.prg = mm1_prg; c.err = err; c.err_len = err_len;
    if (mm1_prg == NULL || out == NULL) { return fail(&c, "mm1_build_weapon_bank: NULL argument"); }
    memset(out, 0, MM1_BANK_SIZE);
    for (w = 1u; w <= 7u; ++w) {
        uint8_t bank = 2u, page = rd(&c, 6u, (uint16_t)(MM1_WEAPON_TILES + w));
        const uint8_t *src;
        if (w == 6u) {                          /* Super Arm: Cut Man's blocks */
            page = rd(&c, 6u, MM1_SUPER_ARM_PAGE);
            bank = rd(&c, 6u, MM1_SUPER_ARM_BANK);
        }
        if (page < 0x80u || page > 0xBFu || bank > 6u) { return fail(&c, "weapon page out of range"); }
        src = &mm1_prg[(size_t)bank * MM1_BANK_SIZE + (size_t)(page - 0x80u) * 0x100u];
        for (k = 0u; k < 16u; ++k) {
            put_tile(&out[(MM1_WPN_PAGE(w) - 0x80u) * 0x100u + k * 16u], &src[k * 16u], 1u);
        }
        if (w == 3u) {      /* Hyper Bomb: its explosion ($D6-$D9) in the page's free $90-$93 */
            const uint8_t *ex = &mm1_prg[2u * MM1_BANK_SIZE + (MM1_EXPLOSION_TILES - 0x8000u)];
            for (k = 0u; k < 4u; ++k) {
                put_tile(&out[(MM1_WPN_PAGE(w) - 0x80u) * 0x100u + k * 16u], &ex[k * 16u], 1u);
            }
        }
    }
    {   /* I and G from MM1's menu font (tiles 3 and 2), recoloured the way
         * MM2's menu letters are drawn: body 2, shadow 1. */
        static const uint8_t k_font_map[4] = { 0u, 2u, 2u, 1u };
        static const uint8_t k_src[2] = { 3u, 2u };      /* I, G */
        for (k = 0u; k < 2u; ++k) {
            const uint8_t *src = &mm1_prg[2u * MM1_BANK_SIZE + (MM1_MENU_FONT - 0x8000u) + k_src[k] * 16u];
            uint8_t *dst = &out[(MM1_WPN_GLYPH_YBASE + 1u - 0x80u) * 0x100u + 0x20u + k * 16u];
            unsigned r, b;
            for (r = 0u; r < 8u; ++r) {
                uint8_t lo = 0u, hi = 0u;
                for (b = 0u; b < 8u; ++b) {
                    uint8_t v = k_font_map[((src[r] >> (7u - b)) & 1u) |
                                           (((src[r + 8u] >> (7u - b)) & 1u) << 1)];
                    lo = (uint8_t)(lo | ((v & 1u) << (7u - b)));
                    hi = (uint8_t)(hi | (((v >> 1) & 1u) << (7u - b)));
                }
                dst[r] = lo;
                dst[8u + r] = hi;
            }
        }
    }
    return 0;
}
