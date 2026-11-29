/* mm3_front.h -- Mega Man 3's front end (docs/MM3_PORT_PLAN.md, N2):
 * the main thread from power-on through the title, the stage select and
 * the boss's intro, transcribed from MM3's code (bank $18 at $8000, the
 * boss intro in bank $03 at $A000, the fixed bank) over the MM3 machine
 * (mm3_machine.h).
 *
 * Between stages (N4): after a stage won (the weapon's screen, the
 * password) and after game over.
 *
 * Not yet: the Wily cell of the select (bank $18 $9ABC), a password past
 * the Wily stages (straight to the ending), Doc Robot's screens; they count
 * a fault and return.
 */
#ifndef MM3_FRONT_H
#define MM3_FRONT_H

#include "core/mm3_machine.h"

/* The main thread ($C8D0) up to the stage's start ($C8F7): the title, the
 * select, the boss intro.  Returns the stage picked ($22), or -1 if the
 * path left what is lifted (m->faults). */
int mm3_front_run(Mm3Machine *m);

/* Bank $18 $9410, after a stage won: the weapon's screen (a Robot Master's
 * stage), the password, the slide to the select, the next boss's intro.
 * Returns the stage picked, or -1 (m->faults). */
int mm3_after_stage(Mm3Machine *m);

/* Bank $18 $985D, the lives spent: GAME OVER, the password, CONTINUE (the
 * stage again) or STAGE SELECT (the slide, the select, the boss's intro).
 * Returns 1, or -1 (m->faults). */
int mm3_game_over(Mm3Machine *m);

/* The Mega Game's entries (N7; the port's own, not MM3's): power on, the
 * progress as a password would give it ($61; weapons: bit n = $A3+n
 * owned), then a Robot Master's intro (cell: the select's, 0-8), MM3's
 * own Doc Robot select (m->mega_doc: those already beaten), or Break Man.
 * Returns the stage for mm3_game_run, which comes back with
 * m->mega_result set; -1 if nothing started. */
enum { MM3_MEGA_KIND_RM, MM3_MEGA_KIND_DOC, MM3_MEGA_KIND_WILY };
int mm3_mega_start(Mm3Machine *m, int kind, uint8_t cell, uint8_t got, uint16_t weapons);

/* The select as it stands, for the Mega Game's band: the eight's ($61 =
 * got), the Doc Robots' (m->mega_doc) or Wily's, drawn in m (its io.frame
 * sees each frame: the last is the picture) and left. */
int mm3_mega_select_picture(Mm3Machine *m, int kind, uint8_t got);

/* The Boss Gauntlet's entry (the port's own): power on, no Robot Master
 * beaten ($61 0: the boss is there), every weapon and Rush's three full
 * ($A3-$AD $9C), then stage `stage` ($22, 0-7: 0 Needle, 1 Magnet,
 * 2 Gemini, 3 Hard, 4 Top, 5 Snake, 6 Spark, 7 Shadow Man) from his boss
 * room (m->boss_room, mm3_game.c: the stage's own start draws the room),
 * Mega Man's energy `hp` units (1-28; $A2 = $80 | hp) from READY on.  No
 * boss intro: the stage's start ($C909) sets up everything it shows --
 * the CHR banks, both palettes, the mirroring, the nametable, the music --
 * whatever the intro left.  Returns the stage for mm3_game_run (it comes
 * back with m->mega_result MM3_MEGA_WON when he is beaten, before the
 * weapon's screen), or -1.
 *
 * A death: $30 == $0E (the host watches it each frame; the ROM would go on
 * to the last checkpoint, lives $AE 2). */
int mm3_gauntlet_start(Mm3Machine *m, uint8_t stage, uint8_t hp);
uint8_t mm3_gauntlet_hp(const Mm3Machine *m);           /* his energy, 0-28 ($A2) */
uint8_t mm3_gauntlet_boss_hp(const Mm3Machine *m);      /* the boss's bar, 0-28 ($B0; 0 before it shows, $B3) */
int mm3_gauntlet_in_boss_room(const Mm3Machine *m);     /* 1: the camera in the boss room ($F9) */

/* L9ABE (bank $18 $9006): Break Man's room set up again, READY next. */
void mm3_wily_retry(Mm3Machine *m);

#endif /* MM3_FRONT_H */
