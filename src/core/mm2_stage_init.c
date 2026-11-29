#include "core/mm2_stage_init.h"

uint8_t mm2_stage_bank_from_stage(uint8_t stage_id) {
    return (uint8_t)(stage_id & 0x07);
}

bool mm2_stage_is_wily(uint8_t stage_id) {
    return (stage_id & 0x08) != 0;
}

bool mm2_stage_init_parse(
    const uint8_t *table,
    size_t table_len,
    MM2StageInitChunk *out_chunks,
    size_t out_capacity,
    size_t *out_count
) {
    size_t i;
    size_t entry_count;
    size_t needed;

    if (table == NULL || out_chunks == NULL || out_count == NULL || table_len == 0) {
        return false;
    }

    entry_count = table[0];
    needed = 1 + (entry_count * 3);
    if (needed > table_len || entry_count > out_capacity) {
        return false;
    }

    for (i = 0; i < entry_count; i++) {
        size_t base = 1 + (i * 3);
        out_chunks[i].ppu_hi_addr = table[base + 0];
        out_chunks[i].page_count = table[base + 1];
        out_chunks[i].bank = table[base + 2];
    }

    *out_count = entry_count;
    return true;
}

bool mm2_stage_init_foreach(
    const uint8_t *table,
    size_t table_len,
    MM2StageInitChunkFn callback,
    void *user
) {
    size_t i;
    size_t entry_count;
    size_t needed;
    MM2StageInitChunk chunk;

    if (table == NULL || callback == NULL || table_len == 0) {
        return false;
    }

    entry_count = table[0];
    needed = 1 + (entry_count * 3);
    if (needed > table_len) {
        return false;
    }

    for (i = 0; i < entry_count; i++) {
        size_t base = 1 + (i * 3);
        chunk.ppu_hi_addr = table[base + 0];
        chunk.page_count = table[base + 1];
        chunk.bank = table[base + 2];

        if (!callback(&chunk, user)) {
            return true;
        }
    }

    return true;
}

bool mm2_stage_init_run(
    const uint8_t *table,
    size_t table_len,
    uint8_t stage_id,
    const MM2StageInitRunIO *io,
    MM2StageInitRunStats *stats
) {
    size_t i;
    size_t page;
    size_t entry_count;
    size_t needed;
    uint8_t stage_bank;
    MM2StageInitChunk chunk;

    if (table == NULL || table_len == 0) {
        return false;
    }

    entry_count = table[0];
    needed = 1 + (entry_count * 3);
    if (needed > table_len) {
        return false;
    }

    stage_bank = mm2_stage_bank_from_stage(stage_id);

    if (stats != NULL) {
        stats->stage_id = stage_id;
        stats->stage_bank = stage_bank;
        stats->chunks_processed = 0;
        stats->pages_transferred = 0;
    }

    for (i = 0; i < entry_count; i++) {
        size_t base = 1 + (i * 3);

        chunk.ppu_hi_addr = table[base + 0];
        chunk.page_count = table[base + 1];
        chunk.bank = table[base + 2];

        if (io != NULL && io->bankswitch != NULL) {
            io->bankswitch(chunk.bank, io->user);
        }

        for (page = 0; page < chunk.page_count; page++) {
            uint8_t source_hi = (uint8_t)(chunk.ppu_hi_addr + page);
            if (io != NULL && io->transfer_page != NULL) {
                if (!io->transfer_page(source_hi, (uint8_t)page, chunk.bank, io->user)) {
                    return false;
                }
            }
            if (stats != NULL) {
                stats->pages_transferred++;
            }
        }

        if (io != NULL && io->bankswitch != NULL) {
            io->bankswitch(stage_bank, io->user);
        }

        if (stats != NULL) {
            stats->chunks_processed++;
        }
    }

    return true;
}

bool mm2_stage_init_run_transfer(
    const uint8_t *table,
    size_t table_len,
    uint8_t stage_id,
    const MM2StageInitRunIO *io,
    MM2StageInitReadByteFn read_byte,
    MM2StageInitWritePpuByteFn write_ppu_byte,
    void *transfer_user,
    MM2StageInitRunStats *stats
) {
    size_t i;
    size_t page;
    size_t lo;
    size_t entry_count;
    size_t needed;
    uint8_t stage_bank;
    MM2StageInitChunk chunk;

    if (table == NULL || table_len == 0 || read_byte == NULL || write_ppu_byte == NULL) {
        return false;
    }

    entry_count = table[0];
    needed = 1 + (entry_count * 3);
    if (needed > table_len) {
        return false;
    }

    stage_bank = mm2_stage_bank_from_stage(stage_id);

    if (stats != NULL) {
        stats->stage_id = stage_id;
        stats->stage_bank = stage_bank;
        stats->chunks_processed = 0;
        stats->pages_transferred = 0;
    }

    for (i = 0; i < entry_count; i++) {
        size_t base = 1 + (i * 3);

        chunk.ppu_hi_addr = table[base + 0];
        chunk.page_count = table[base + 1];
        chunk.bank = table[base + 2];

        if (io != NULL && io->bankswitch != NULL) {
            io->bankswitch(chunk.bank, io->user);
        }

        for (page = 0; page < chunk.page_count; page++) {
            uint16_t source_base = (uint16_t)((uint16_t)(chunk.ppu_hi_addr + page) << 8);
            for (lo = 0; lo <= 0xFF; lo++) {
                uint16_t addr = (uint16_t)(source_base + (uint16_t)lo);
                uint8_t value = read_byte(chunk.bank, addr, transfer_user);
                write_ppu_byte(value, transfer_user);
            }
            if (stats != NULL) {
                stats->pages_transferred++;
            }
        }

        if (io != NULL && io->bankswitch != NULL) {
            io->bankswitch(stage_bank, io->user);
        }

        if (stats != NULL) {
            stats->chunks_processed++;
        }
    }

    return true;
}
