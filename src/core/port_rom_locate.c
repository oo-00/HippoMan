/* port_rom_locate.c -- see port_rom_locate.h. */
#include "core/port_rom_locate.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/port_rom_prints.inc"

#define B      PORT_ROM_BLOCK
#define HP     0x100000001B3ull            /* the polynomial's base (tools/rom_prints.py) */
#define MAXCAND 4u                         /* positions kept per distinct block */
#define FILE_MAX (8u * 1024u * 1024u)      /* no NES ROM is bigger */

static uint64_t mix(uint64_t h)
{
    h ^= h >> 30; h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 27; h *= 0x94D049BB133111EBull;
    h ^= h >> 31;
    return h;
}

static uint64_t raw_hash(const uint8_t *p)
{
    uint64_t h = 0u;
    unsigned i;
    for (i = 0u; i < B; ++i) { h = h * HP + p[i]; }
    return h;
}

static uint64_t block_hash(const uint8_t *p) { return mix(raw_hash(p)); }

const PortRomPrints *port_rom_prints(int game)
{
    return (game >= 1 && game <= PORT_ROM_GAMES && k_prints[game].hash != NULL) ? &k_prints[game] : NULL;
}

/* ── Every game's blocks in one table ──────────────────────────────────────
 * Blocks with one hash (the same bytes: fill, repeated tiles) share a class;
 * the table maps a hash to its class, and each class lists its blocks. */
#define NBLK_MAX 12288u
#define TBL      32768u                    /* power of two, > 2 x the classes */

static uint32_t s_nblk;                    /* blocks, all games */
static uint64_t s_cls_hash[NBLK_MAX];
static uint32_t s_ncls;
static uint16_t s_tbl[TBL];                /* class + 1; 0 = empty */
static uint32_t s_cls_first[NBLK_MAX + 1]; /* CSR: class -> its blocks */
static uint32_t s_cls_blk[NBLK_MAX];       /* global block ids */
static uint32_t s_blk_cls[NBLK_MAX];       /* global block -> class */
static uint32_t s_game_base[PORT_ROM_GAMES + 2];
static int      s_ready;
static uint64_t s_pow_b1;                  /* HP^(B-1) */

static int cls_of(uint64_t h)
{
    uint32_t i = (uint32_t)h & (TBL - 1u);
    while (s_tbl[i] != 0u) {
        if (s_cls_hash[s_tbl[i] - 1u] == h) { return (int)s_tbl[i] - 1; }
        i = (i + 1u) & (TBL - 1u);
    }
    return -1;
}

static void tables_init(void)
{
    static uint32_t count[NBLK_MAX];
    uint32_t g, b, n = 0u, c;
    unsigned i;
    if (s_ready) { return; }
    s_pow_b1 = 1u;
    for (i = 1u; i < B; ++i) { s_pow_b1 *= HP; }
    for (g = 1u; g <= PORT_ROM_GAMES; ++g) {
        s_game_base[g] = n;
        if (k_prints[g].hash == NULL) { continue; }
        for (b = 0u; b < k_prints[g].blocks && n < NBLK_MAX; ++b, ++n) {
            uint64_t h = k_prints[g].hash[b];
            int      k = cls_of(h);
            if (k < 0) {
                uint32_t j = (uint32_t)h & (TBL - 1u);
                while (s_tbl[j] != 0u) { j = (j + 1u) & (TBL - 1u); }
                k = (int)s_ncls++;
                s_cls_hash[k] = h;
                s_tbl[j] = (uint16_t)(k + 1);
            }
            s_blk_cls[n] = (uint32_t)k;
        }
    }
    s_game_base[PORT_ROM_GAMES + 1] = n;
    s_nblk = n;
    memset(count, 0, sizeof count);
    for (b = 0u; b < n; ++b) { count[s_blk_cls[b]]++; }
    s_cls_first[0] = 0u;
    for (c = 0u; c < s_ncls; ++c) { s_cls_first[c + 1u] = s_cls_first[c] + count[c]; count[c] = 0u; }
    for (b = 0u; b < n; ++b) {
        c = s_blk_cls[b];
        s_cls_blk[s_cls_first[c] + count[c]++] = b;
    }
    s_ready = 1;
}

/* Roll the hash over every offset of data; for each offset whose block is
 * one of ours, call back with its class. */
typedef void (*HitFn)(void *user, uint32_t cls, size_t off);

static void roll(const uint8_t *data, size_t len, HitFn fn, void *user)
{
    uint64_t h;
    size_t   off;
    if (len < B) { return; }
    h = raw_hash(data);
    for (off = 0u;; ++off) {
        int k = cls_of(mix(h));
        if (k >= 0) { fn(user, (uint32_t)k, off); }
        if (off + B >= len) { break; }
        h = (h - data[off] * s_pow_b1) * HP + data[off + B];
    }
}

static void mark_hit(void *user, uint32_t cls, size_t off)
{
    (void)off;
    ((uint8_t *)user)[cls] = 1u;
}

PortRomLocate port_rom_locate(const uint8_t *data, size_t len)
{
    static uint8_t seen[NBLK_MAX];
    PortRomLocate  best;
    uint32_t       g, b;
    memset(&best, 0, sizeof best);
    tables_init();
    if (data == NULL || len > FILE_MAX) { return best; }
    memset(seen, 0, s_ncls);
    roll(data, len, mark_hit, seen);
    best.blocks = 1u;                      /* 0/1 to start: any find beats it */
    for (g = 1u; g <= PORT_ROM_GAMES; ++g) {
        uint32_t lo = s_game_base[g], hi = s_game_base[g + 1u], found = 0u;
        if (hi <= lo) { continue; }
        for (b = lo; b < hi; ++b) { found += seen[s_blk_cls[b]]; }
        if ((uint64_t)found * best.blocks > (uint64_t)best.found * (hi - lo)) {
            best.game   = (uint8_t)g;
            best.found  = found;
            best.blocks = hi - lo;
        }
    }
    if (best.found == 0u) { memset(&best, 0, sizeof best); }
    best.exact = (uint8_t)(best.blocks > 0u && best.found == best.blocks);
    return best;
}

int port_rom_locate_ok(const PortRomLocate *l)
{
    return l != NULL && l->game != 0u && l->blocks > 0u &&
           (uint64_t)l->found * 1000u >= (uint64_t)PORT_ROM_ACCEPT_PERMILLE * l->blocks;
}

/* ── The rebuild ──────────────────────────────────────────────────────────── */

typedef struct {
    uint32_t lo, hi;                       /* the game's global block range */
    uint32_t (*pos)[MAXCAND];              /* per class: where it was seen */
    uint8_t  *npos;
} Cands;

static void keep_pos(void *user, uint32_t cls, size_t off)
{
    Cands *c = (Cands *)user;
    if (c->npos[cls] < MAXCAND) { c->pos[cls][c->npos[cls]++] = (uint32_t)off; }
}

uint8_t *port_rom_rebuild(int game, const uint8_t *data, size_t len,
                          size_t *out_len, PortRomLocate *info)
{
    const PortRomPrints *p = port_rom_prints(game);
    Cands     c;
    uint8_t  *out, *body;
    size_t    blen;
    long long delta;                       /* file offset - reference offset, as last found */
    uint32_t  b, found = 0u;

    tables_init();
    if (info != NULL) { memset(info, 0, sizeof *info); }
    if (p == NULL || data == NULL || len > FILE_MAX) { return NULL; }
    blen = (size_t)p->blocks * B;
    out = (uint8_t *)calloc(16u + blen, 1u);
    c.pos  = (uint32_t (*)[MAXCAND])malloc(sizeof *c.pos * (s_ncls ? s_ncls : 1u));
    c.npos = (uint8_t *)calloc(s_ncls ? s_ncls : 1u, 1u);
    if (out == NULL || c.pos == NULL || c.npos == NULL) {
        free(out); free(c.pos); free(c.npos);
        return NULL;
    }
    c.lo = s_game_base[game];
    c.hi = s_game_base[game + 1];
    roll(data, len, keep_pos, &c);

    memcpy(out, "NES\x1A", 4);
    out[4] = p->prg16; out[5] = p->chr8; out[6] = p->flags6; out[7] = p->flags7;
    body = out + 16;

    /* Where the body starts if the file is laid out like the reference: after
     * an iNES header (and its trainer), or at 0 for a headerless file. */
    delta = 0;
    if (len >= 16u && memcmp(data, "NES\x1A", 4) == 0) { delta = 16 + ((data[6] & 0x04u) ? 512 : 0); }

    for (b = 0u; b < p->blocks; ++b) {
        uint32_t  cls = s_blk_cls[c.lo + b];
        long long ref = (long long)b * B, e = ref + delta, pick = -1;
        unsigned  k;
        /* Where the last block said it would be, if it is there... */
        if (e >= 0 && (size_t)e + B <= len && block_hash(data + e) == p->hash[b]) {
            pick = e;
        } else {
            /* ...else the sighting nearest to that. */
            long long bestd = -1;
            for (k = 0u; k < c.npos[cls]; ++k) {
                long long d = (long long)c.pos[cls][k] - e;
                if (d < 0) { d = -d; }
                if (bestd < 0 || d < bestd) { bestd = d; pick = c.pos[cls][k]; }
            }
        }
        if (pick >= 0) {
            memcpy(body + ref, data + pick, B);
            /* Follow the copy's layout from here only on a sighting that
             * says where it is: the expected place, or the one place bytes
             * no other block has are.  Fill seen in many places, or a block
             * the reference has twice, says nothing. */
            if (pick == e || (c.npos[cls] == 1u && s_cls_first[cls + 1u] - s_cls_first[cls] == 1u)) {
                delta = pick - ref;
            }
            found++;
        } else {
            /* Not in the file: the copy's own bytes where its neighbours put
             * them (a revision's change keeps its place), clipped to the file. */
            long long i;
            for (i = 0; i < (long long)B; ++i) {
                long long at = e + i;
                body[ref + i] = (at >= 0 && at < (long long)len) ? data[at] : 0u;
            }
        }
    }
    free(c.pos); free(c.npos);
    if (info != NULL) {
        info->game = (uint8_t)game;
        info->found = found;
        info->blocks = p->blocks;
        info->exact = (uint8_t)(found == p->blocks);
    }
    *out_len = 16u + blen;
    return out;
}

int port_rom_body_ok(int game, const uint8_t *body, size_t n)
{
    const PortRomPrints *p = port_rom_prints(game);
    size_t   k;
    uint32_t b, found = 0u;
    if (p == NULL || body == NULL || n < (size_t)p->blocks * B) { return 0; }
    for (k = 0u; k < port_rom_known_count; ++k) {
        const PortRomKnown *e = &port_rom_known[k];
        size_t need = (size_t)e->prg16 * 0x4000u + (e->body == PORT_ROM_BODY_PRG_CHR ? (size_t)e->chr8 * 0x2000u : 0u);
        if (e->game == game && need <= n && port_rom_crc32(body, need) == e->crc) { return 1; }
    }
    for (b = 0u; b < p->blocks; ++b) { found += (block_hash(body + (size_t)b * B) == p->hash[b]); }
    return (uint64_t)found * 1000u >= (uint64_t)PORT_ROM_ACCEPT_PERMILLE * p->blocks;
}

uint8_t *port_rom_load(const char *path, size_t *len, PortRomId *id)
{
    FILE     *f;
    long      n;
    uint8_t  *d, *r;
    size_t    rlen = 0u;
    PortRomId tmp;
    if (id == NULL) { id = &tmp; }
    id->game = 0u; id->verified = 0u; id->what = "CANNOT READ IT";
    *len = 0u;
    if (path == NULL || (f = fopen(path, "rb")) == NULL) { return NULL; }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0 ||
        (size_t)n > FILE_MAX) {
        fclose(f);
        return NULL;
    }
    d = (uint8_t *)malloc(n > 0 ? (size_t)n : 1u);
    if (d == NULL || fread(d, 1u, (size_t)n, f) != (size_t)n) { free(d); fclose(f); return NULL; }
    fclose(f);
    *len = (size_t)n;
    *id = port_rom_identify(d, *len);
    if (id->game == 0u || port_rom_identify_known(d, *len)) { return d; }
    {
        PortRomLocate l = port_rom_locate(d, *len);
        if (l.game != id->game || !port_rom_locate_ok(&l)) { return d; }
    }
    r = port_rom_rebuild(id->game, d, *len, &rlen, NULL);
    if (r == NULL) { return d; }
    free(d);
    *len = rlen;
    return r;
}
