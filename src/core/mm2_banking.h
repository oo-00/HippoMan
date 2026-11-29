#ifndef MM2_BANKING_H
#define MM2_BANKING_H

#include "mm2_types.h"

typedef void (*MM2MapperWriteFn)(uint16_t addr, uint8_t value, void *user);
typedef void (*MM2NmiAudioFn)(void *user);
typedef void (*MM2NmiTrackQueueFn)(uint8_t track_id, void *user);

typedef struct MM2BankingState {
    uint8_t zcurrent_bankswitch;
    uint8_t zundo_bankswitch;
    uint8_t zbankswitch_status;
    uint8_t zdelay_track_queue;
    uint8_t ztrack_queue_pointer;
    uint8_t track_queue[16];
} MM2BankingState;

typedef struct MM2BankingIO {
    MM2MapperWriteFn write_mapper;
    MM2NmiAudioFn nmi_audio_processing;
    MM2NmiTrackQueueFn nmi_audio_track_queue;
    void *user;
} MM2BankingIO;

void mm2_mmc1_control(MM2BankingState *state, const MM2BankingIO *io, uint8_t value);
void mm2_bankswitch(MM2BankingState *state, const MM2BankingIO *io, uint8_t bank_value);
void mm2_track_queue_push(MM2BankingState *state, uint8_t track_id);

#endif
