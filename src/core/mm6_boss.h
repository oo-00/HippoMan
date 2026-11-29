/* mm6_boss.h -- Mega Man 6's boss door, boss room, the arrival and the
 * Robot Master (docs/MM456_PORT_PLAN.md, R4; mm6_boss.c). */
#ifndef MM6_BOSS_H
#define MM6_BOSS_H

#include "core/mm6_machine.h"

/* $3ED441: the boss door, when Mega Man is at the screen's right edge
 * ($80: the door's first block, bit 0: left open behind him). */
void mm6_boss_door(Mm6Machine *m, Mm6Regs *r);

/* $3ED92E: a 16x16 block of the door ($80 its index) into the PPU queue at
 * the point $4D/$4E. */
void mm6_door_block(Mm6Machine *m);

/* The boss room's screen object from $3FF946 (its init) or a resume point
 * of it (mm6_object_code's contract). */
int mm6_boss_room(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout);

/* $3FFA5F: the room's colours down, the Robot Master's CHR, his arrival
 * into slot 8 (R6: the refights' rooms). */
void mm6_boss_arrival(Mm6Machine *m, Mm6Regs *r);

#endif /* MM6_BOSS_H */
