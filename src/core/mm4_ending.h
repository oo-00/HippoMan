/* mm4_ending.h -- Mega Man 4's castles' scenes and its ending
 * (docs/MM456_PORT_PLAN.md, P6): a castle stage won ($398CAB: the next
 * stage's castle screen, or after Dr. Cossack's last the scene into Dr.
 * Wily's castle $3990C7), and the ending ($1B8003) with its credits. */
#ifndef MM4_ENDING_H
#define MM4_ENDING_H

#include "core/mm4_machine.h"

/* Bank $1B $8003 (the stage loop's timer out with $30 = $13): the ending,
 * the credits and the last scene, which never ends. */
void mm4_ending(Mm4Machine *m);

/* Bank $39 $3990C7: after Dr. Cossack's castle ($AA = $0F), the scene
 * that carries on into Dr. Wily's castle screen ($83E8).  Returns its
 * stage ($22), or -1. */
int mm4_cossack_scene(Mm4Machine *m);

/* mm4_password.c: $398CAB, a castle stage won ($AA's bit already set):
 * $AA < $0F Dr. Cossack's castle screen again ($833C), $0F the scene
 * ($90C7), above Dr. Wily's ($83E8).  Returns the next stage ($22), or -1. */
int mm4_castle_won(Mm4Machine *m);
/* mm4_password.c: $3983E8, Dr. Wily's castle screen. */
int mm4_castle_wily(Mm4Machine *m);

/* mm4_game.c: $E286, block $29 of screen $1C redrawn through the NMI's
 * queue, Y its nametable offset ($E262 without its tests). */
void mm4_draw_block_e286(Mm4Machine *m, uint8_t y);
/* mm4_game.c: $E35C, a row of four blocks ($1B) or the attributes. */
void mm4_special_e35c(Mm4Machine *m);

#endif /* MM4_ENDING_H */
