/* mm3_player.h -- Mega Man in Mega Man 3 (docs/MM3_PORT_PLAN.md, N3):
 * slot 0's state machine, transcribed from MM3's fixed bank ($CD34, and
 * the states in its table at $CD9A/$CDB0).
 *
 * Lifted: 0 on the ground (walk, turn, jump, slide, fire), 1 in the air,
 * 2 sliding, 3 on a ladder, 4 beaming in, 6 hurt, 9 waiting for a boss,
 * $0C the boss beaten (the weapon's pieces, bank 2's menu: mm3_menu.h),
 * $0D teleporting out, $0E dead, and the buster's shot.  The other states
 * (Rush, the weapons' own) count a fault until their milestone.
 */
#ifndef MM3_PLAYER_H
#define MM3_PLAYER_H

#include "core/mm3_machine.h"

void mm3_player(Mm3Machine *m);                 /* $CD34: one frame of slot 0 */

#endif /* MM3_PLAYER_H */
