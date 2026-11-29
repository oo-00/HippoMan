/* mm4_cpu_state.h -- the registers of mm4_cpu.h's small 6502 (apart, so
 * the machine can hold them). */
#ifndef MM4_CPU_STATE_H
#define MM4_CPU_STATE_H

#include <stdint.h>

typedef struct {
    uint16_t pc;
    uint8_t  a, x, y, p, sp;
    uint8_t  stack[256];
} Mm4CpuState;

#endif /* MM4_CPU_STATE_H */
