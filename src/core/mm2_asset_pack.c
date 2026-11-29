/*
 * mm2_asset_pack.c — reader and writer for the content-typed asset container.
 *
 * The reader half is what the game links against: read-only, allocation-free,
 * and fully bounds-checked at open() so no later lookup can escape the buffer.
 * The writer half exists only for tools/extractors, but lives here so the two
 * ends of the format are edited together.
 */
#include <stdlib.h>
#include <string.h>

#include "core/mm2_asset_pack.h"

/* ── little-endian scalars ───────────────────────────────────────────────
 * Written and read byte-wise so a pack built on one host loads on any other. */

static uint32_t rd_u32(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static void wr_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* ── reader ──────────────────────────────────────────────────────────── */

MM2AssetStatus mm2_asset_pack_open(MM2AssetPack *pack,
                                   const uint8_t *data, size_t size)
{
    uint32_t count;
    uint32_t dir_off;
    uint32_t i;

    if (pack == NULL || data == NULL) { return MM2_ASSET_ERR_ARGS; }
    memset(pack, 0, sizeof *pack);

    if (size < MM2_ASSET_PACK_HEADER) { return MM2_ASSET_ERR_TRUNCATED; }
    if (memcmp(data, MM2_ASSET_PACK_MAGIC, MM2_ASSET_PACK_MAGIC_LEN) != 0) {
        return MM2_ASSET_ERR_MAGIC;
    }

    pack->version = rd_u32(data + 8);
    if (pack->version > MM2_ASSET_PACK_VERSION) { return MM2_ASSET_ERR_VERSION; }

    count   = rd_u32(data + 12);
    dir_off = rd_u32(data + 16);

    /* Directory must fit.  Compute the span in a way that cannot overflow:
     * count is bounded by the remaining bytes before it is multiplied. */
    if (dir_off < MM2_ASSET_PACK_HEADER || dir_off > size) {
        return MM2_ASSET_ERR_TRUNCATED;
    }
    if (count > (size - dir_off) / MM2_ASSET_PACK_DIRENT) {
        return MM2_ASSET_ERR_TRUNCATED;
    }

    /* Bounds-check every chunk now, so lookups later need no checks at all. */
    for (i = 0u; i < count; i++) {
        const uint8_t *e = data + dir_off + (size_t)i * MM2_ASSET_PACK_DIRENT;
        uint32_t off = rd_u32(e + 8);
        uint32_t len = rd_u32(e + 12);
        if (off > size || len > (uint32_t)(size - off)) {
            return MM2_ASSET_ERR_TRUNCATED;
        }
    }

    pack->data        = data;
    pack->size        = size;
    pack->chunk_count = count;
    pack->dir_offset  = dir_off;
    memcpy(pack->source_sha1, data + 20, sizeof pack->source_sha1);
    return MM2_ASSET_OK;
}

MM2AssetStatus mm2_asset_get(const MM2AssetPack *pack,
                             MM2AssetType type, uint32_t id,
                             const uint8_t **out_ptr, size_t *out_len)
{
    uint32_t i;

    if (out_ptr != NULL) { *out_ptr = NULL; }
    if (out_len != NULL) { *out_len = 0u; }
    if (pack == NULL || pack->data == NULL) { return MM2_ASSET_ERR_ARGS; }

    for (i = 0u; i < pack->chunk_count; i++) {
        const uint8_t *e = pack->data + pack->dir_offset
                         + (size_t)i * MM2_ASSET_PACK_DIRENT;
        if (rd_u32(e) != (uint32_t)type || rd_u32(e + 4) != id) { continue; }
        if (out_ptr != NULL) { *out_ptr = pack->data + rd_u32(e + 8); }
        if (out_len != NULL) { *out_len = (size_t)rd_u32(e + 12); }
        return MM2_ASSET_OK;
    }
    return MM2_ASSET_ERR_NOT_FOUND;
}

const uint8_t *mm2_asset_get_sized(const MM2AssetPack *pack,
                                   MM2AssetType type, uint32_t id,
                                   size_t expect_len)
{
    const uint8_t *p = NULL;
    size_t         n = 0u;

    if (mm2_asset_get(pack, type, id, &p, &n) != MM2_ASSET_OK) { return NULL; }
    return (n == expect_len) ? p : NULL;
}

const char *mm2_asset_status_str(MM2AssetStatus st)
{
    switch (st) {
    case MM2_ASSET_OK:            return "ok";
    case MM2_ASSET_ERR_ARGS:      return "bad arguments";
    case MM2_ASSET_ERR_MAGIC:     return "not an MM2PACK file";
    case MM2_ASSET_ERR_VERSION:   return "pack is from a newer format version";
    case MM2_ASSET_ERR_TRUNCATED: return "pack is truncated or malformed";
    case MM2_ASSET_ERR_NOT_FOUND: return "no such chunk";
    default:                      return "unknown";
    }
}

/* ── writer ──────────────────────────────────────────────────────────── */

typedef struct WChunk {
    uint32_t type;
    uint32_t id;
    uint8_t *data;
    size_t   len;
} WChunk;

struct MM2AssetWriter {
    WChunk  *chunks;
    size_t   count;
    size_t   cap;
    uint8_t  source_sha1[20];
};

MM2AssetWriter *mm2_asset_writer_new(const uint8_t source_sha1[20])
{
    MM2AssetWriter *w = (MM2AssetWriter *)calloc(1u, sizeof *w);
    if (w == NULL) { return NULL; }
    if (source_sha1 != NULL) {
        memcpy(w->source_sha1, source_sha1, sizeof w->source_sha1);
    }
    return w;
}

void mm2_asset_writer_free(MM2AssetWriter *w)
{
    size_t i;
    if (w == NULL) { return; }
    for (i = 0u; i < w->count; i++) { free(w->chunks[i].data); }
    free(w->chunks);
    free(w);
}

bool mm2_asset_writer_add(MM2AssetWriter *w, MM2AssetType type, uint32_t id,
                          const uint8_t *data, size_t len)
{
    size_t i;
    WChunk *c;

    if (w == NULL || (data == NULL && len != 0u)) { return false; }

    for (i = 0u; i < w->count; i++) {
        if (w->chunks[i].type == (uint32_t)type && w->chunks[i].id == id) {
            return false; /* duplicate (type, id): an extractor bug */
        }
    }

    if (w->count == w->cap) {
        size_t  cap = (w->cap == 0u) ? 16u : w->cap * 2u;
        WChunk *nc  = (WChunk *)realloc(w->chunks, cap * sizeof *nc);
        if (nc == NULL) { return false; }
        w->chunks = nc;
        w->cap    = cap;
    }

    c = &w->chunks[w->count];
    c->type = (uint32_t)type;
    c->id   = id;
    c->len  = len;
    c->data = NULL;
    if (len != 0u) {
        c->data = (uint8_t *)malloc(len);
        if (c->data == NULL) { return false; }
        memcpy(c->data, data, len);
    }
    w->count++;
    return true;
}

static int chunk_cmp(const void *a, const void *b)
{
    const WChunk *x = (const WChunk *)a;
    const WChunk *y = (const WChunk *)b;
    if (x->type != y->type) { return (x->type < y->type) ? -1 : 1; }
    if (x->id   != y->id)   { return (x->id   < y->id)   ? -1 : 1; }
    return 0;
}

bool mm2_asset_writer_finish(MM2AssetWriter *w,
                             uint8_t **out_data, size_t *out_len)
{
    size_t   total;
    size_t   payload_off;
    size_t   cursor;
    size_t   i;
    uint8_t *buf;

    if (w == NULL || out_data == NULL || out_len == NULL) { return false; }
    *out_data = NULL;
    *out_len  = 0u;

    /* Sorted directory: a pack built twice from the same ROM is byte-identical,
     * which is what lets the build verify one by hash. */
    if (w->count > 1u) {
        qsort(w->chunks, w->count, sizeof w->chunks[0], chunk_cmp);
    }

    payload_off = MM2_ASSET_PACK_HEADER + w->count * MM2_ASSET_PACK_DIRENT;
    total = payload_off;
    for (i = 0u; i < w->count; i++) { total += w->chunks[i].len; }

    buf = (uint8_t *)calloc(1u, total);
    if (buf == NULL) { return false; }

    memcpy(buf, MM2_ASSET_PACK_MAGIC, MM2_ASSET_PACK_MAGIC_LEN);
    wr_u32(buf + 8,  MM2_ASSET_PACK_VERSION);
    wr_u32(buf + 12, (uint32_t)w->count);
    wr_u32(buf + 16, MM2_ASSET_PACK_HEADER);
    memcpy(buf + 20, w->source_sha1, sizeof w->source_sha1);

    cursor = payload_off;
    for (i = 0u; i < w->count; i++) {
        uint8_t *e = buf + MM2_ASSET_PACK_HEADER + i * MM2_ASSET_PACK_DIRENT;
        wr_u32(e,      w->chunks[i].type);
        wr_u32(e + 4,  w->chunks[i].id);
        wr_u32(e + 8,  (uint32_t)cursor);
        wr_u32(e + 12, (uint32_t)w->chunks[i].len);
        if (w->chunks[i].len != 0u) {
            memcpy(buf + cursor, w->chunks[i].data, w->chunks[i].len);
            cursor += w->chunks[i].len;
        }
    }

    *out_data = buf;
    *out_len  = total;
    return true;
}
