#include "core/mm2_banking.h"

#define MMC1_CONTROL_ADDR ((uint16_t)0x9FFF)
#define MMC1_PRG_BANK_ADDR ((uint16_t)0xFFF0)
#define NMI_AUDIO_BANK_VALUE ((uint8_t)0x0C)

static void mm2_write_mmc1_serial(const MM2BankingIO *io, uint16_t addr, uint8_t value) {
    uint8_t v = value;
    if (io == NULL || io->write_mapper == NULL) {
        return;
    }

    /* MMC1 serial write sequence: write bit0, then shift source and repeat 5x. */
    io->write_mapper(addr, v, io->user);
    v >>= 1;
    io->write_mapper(addr, v, io->user);
    v >>= 1;
    io->write_mapper(addr, v, io->user);
    v >>= 1;
    io->write_mapper(addr, v, io->user);
    v >>= 1;
    io->write_mapper(addr, v, io->user);
}

void mm2_mmc1_control(MM2BankingState *state, const MM2BankingIO *io, uint8_t value) {
    (void)state;
    mm2_write_mmc1_serial(io, MMC1_CONTROL_ADDR, value);
}

void mm2_track_queue_push(MM2BankingState *state, uint8_t track_id) {
    if (state == NULL) {
        return;
    }
    if (state->ztrack_queue_pointer >= (uint8_t)16) {
        return;
    }
    state->track_queue[state->ztrack_queue_pointer] = track_id;
    state->ztrack_queue_pointer++;
}

void mm2_bankswitch(MM2BankingState *state, const MM2BankingIO *io, uint8_t bank_value) {
    uint8_t queue_index;

    if (state == NULL) {
        return;
    }

    state->zcurrent_bankswitch = bank_value;
    state->zundo_bankswitch = bank_value;
    state->zbankswitch_status++;
    mm2_write_mmc1_serial(io, MMC1_PRG_BANK_ADDR, bank_value);
    state->zbankswitch_status = 0;

    if (state->zdelay_track_queue == 0) {
        return;
    }

    mm2_write_mmc1_serial(io, MMC1_PRG_BANK_ADDR, NMI_AUDIO_BANK_VALUE);
    if (io != NULL && io->nmi_audio_processing != NULL) {
        io->nmi_audio_processing(io->user);
    }

    while (state->ztrack_queue_pointer != 0) {
        queue_index = (uint8_t)(state->ztrack_queue_pointer - 1);
        if (io != NULL && io->nmi_audio_track_queue != NULL) {
            io->nmi_audio_track_queue(state->track_queue[queue_index], io->user);
        }
        state->ztrack_queue_pointer = queue_index;
    }

    state->zdelay_track_queue = 0;
    mm2_bankswitch(state, io, state->zundo_bankswitch);
}
