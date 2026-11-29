#ifndef MM2_STAGE_INIT_H
#define MM2_STAGE_INIT_H

#include "mm2_types.h"

typedef struct MM2StageInitChunk {
    uint8_t ppu_hi_addr;
    uint8_t page_count;
    uint8_t bank;
} MM2StageInitChunk;

typedef bool (*MM2StageInitChunkFn)(const MM2StageInitChunk *chunk, void *user);
typedef void (*MM2StageInitBankswitchFn)(uint8_t bank, void *user);
typedef bool (*MM2StageInitTransferPageFn)(
    uint8_t source_hi_addr,
    uint8_t page_index,
    uint8_t bank,
    void *user
);
typedef uint8_t (*MM2StageInitReadByteFn)(uint8_t bank, uint16_t addr, void *user);
typedef void (*MM2StageInitWritePpuByteFn)(uint8_t value, void *user);

typedef struct MM2StageInitRunIO {
    MM2StageInitBankswitchFn bankswitch;
    MM2StageInitTransferPageFn transfer_page;
    void *user;
} MM2StageInitRunIO;

typedef struct MM2StageInitRunStats {
    uint8_t stage_id;
    uint8_t stage_bank;
    size_t chunks_processed;
    size_t pages_transferred;
} MM2StageInitRunStats;

uint8_t mm2_stage_bank_from_stage(uint8_t stage_id);
bool mm2_stage_is_wily(uint8_t stage_id);

bool mm2_stage_init_parse(
    const uint8_t *table,
    size_t table_len,
    MM2StageInitChunk *out_chunks,
    size_t out_capacity,
    size_t *out_count
);

bool mm2_stage_init_foreach(
    const uint8_t *table,
    size_t table_len,
    MM2StageInitChunkFn callback,
    void *user
);

bool mm2_stage_init_run(
    const uint8_t *table,
    size_t table_len,
    uint8_t stage_id,
    const MM2StageInitRunIO *io,
    MM2StageInitRunStats *stats
);

bool mm2_stage_init_run_transfer(
    const uint8_t *table,
    size_t table_len,
    uint8_t stage_id,
    const MM2StageInitRunIO *io,
    MM2StageInitReadByteFn read_byte,
    MM2StageInitWritePpuByteFn write_ppu_byte,
    void *transfer_user,
    MM2StageInitRunStats *stats
);

#endif
