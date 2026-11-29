/* mm4_cpu.h -- a small 6502 over the MM4 machine, for the one place the
 * lift needs the ROM's instructions one by one (docs/MM456_PORT_PLAN.md,
 * P4): thread 1's pass ($C4D9) cut by an NMI.
 *
 * With enemies, thread 0's logic can take so much of a frame that the NMI
 * comes while thread 1 ($C4D9: the random number, bank $20's palette
 * animations, $FF37's bank switch) is part way through its pass.  What is
 * done by then shows (the palette upload flag $18, the banks, the sound
 * deferred by $F7), and the rest runs after thread 0's next frame, with its
 * registers as the NMI left them.  The C cannot stop a transcribed routine
 * half way, so for those frames the pass is run here, instruction by
 * instruction, from the ROM, up to the capture's place (tools/
 * capture_mm4_state.lua's T lines: the return PC and A, X, Y, P), and
 * resumed from there as the NMI returns into it -- before thread 0's next
 * frame.  Its stack is its own (thread 1's page, $0160-$017F, is not
 * compared). */
#ifndef MM4_CPU_H
#define MM4_CPU_H

#include <stdint.h>

#include "core/mm4_cpu_state.h"
#include "core/mm4_machine.h"

typedef Mm4CpuState Mm4Cpu;

/* One instruction.  Returns 0, or -1 on an opcode it does not know. */
int mm4_cpu_step(Mm4Machine *m, Mm4Cpu *c);

#endif /* MM4_CPU_H */
