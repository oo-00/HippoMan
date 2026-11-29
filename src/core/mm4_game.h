/* mm4_game.h -- Mega Man 4's main thread ($C50C, docs/MM456_PORT_PLAN.md):
 * thread 1 started, the front end (bank $39), then the stages (P3): the
 * stage's start ($C541: the first screen drawn, READY, the beam), the frame
 * loop ($C6F3: Mega Man (mm4_player.h), the objects (bank $3A), the camera
 * (mm4_stage.h), the spawner -- faulted unless m->no_spawn --, the fixed
 * bank's per-frame specials, the sprites), and a death's timer back to the
 * start or the checkpoint ($1F); Start: the weapon menu ($3C9600,
 * mm4_menu.c).  Where the lift stops it faults (the castles', P6). */
#ifndef MM4_GAME_H
#define MM4_GAME_H

#include "core/mm4_machine.h"

/* From reset: runs until the lift stops (m->faults). */
void mm4_main(Mm4Machine *m);

/* $C539: the stages from the one picked ($22), for the Mega Game
 * (mm4_mega.h): back with m->mega_result set, or where the lift stops. */
void mm4_game_stages(Mm4Machine *m);

/* $E262: the 32x32 block $1D (bit 7: pending; bit 6 the other nametable)
 * of screen $1C queued for the NMI. */
void mm4_draw_block(Mm4Machine *m);

/* $3C9600: the weapon menu (Start), mm4_menu.c. */
void mm4_menu(Mm4Machine *m);

/* The knob m->boss_room's rooms (mm4_game.c): Robot Master stage 0-7's
 * boss room, its screen ($F9) and room ($2B & $0F); $FF past 7. */
uint8_t mm4_boss_room_screen(uint8_t stage);
uint8_t mm4_boss_room_room(uint8_t stage);

/* The Boss Gauntlet's win flow (m->ga, ga_flow.h; off: nothing): hooks at
 * $35AFD4 (his death) and $35B051 (the victory's wait), X his slot. */
void mm4_ga_beaten(Mm4Machine *m);
void mm4_ga_out(Mm4Machine *m, uint8_t x);

#endif /* MM4_GAME_H */
