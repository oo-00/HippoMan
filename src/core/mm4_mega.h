/* mm4_mega.h -- the Mega Game's MM4 entries (as MM3's, docs/MM3_PORT_PLAN.md
 * N7): the lifted MM4 run nested from the port's own select -- a Robot
 * Master's stage or the castles' run -- and brought back (m->mega) with
 * m->mega_result (MM4_MEGA_*, mm4_machine.h):
 *   WON     a Robot Master's stage won, before the weapon's screen ($A9 has
 *           his bit, his weapon and adaptor granted full);
 *   QUIT    GAME OVER's STAGE SELECT (no password shown);
 *   ENDING  the ending, the credits rolled, then Start in the last scene.
 * A castle stage won carries on as the ROM does (the next castle screen,
 * Dr. Cossack's scene into Dr. Wily's castle); a castle's GAME OVER is
 * CONTINUE only (the ROM's), so the castle only ever comes back ENDING.
 *
 * Weapons: bit n = $B0 + n owned, full ($9C) -- 1 Rush Coil (always his),
 * 2 Rush Jet, 3 Rush Marine, 4 Rain Flush, 5 the Wire, 6 the Balloon,
 * 7 Dive Missile, 8 Ring Boomerang, 9 Drill Bomb, 10 Dust Crusher,
 * 11 Pharaoh Shot, 12 Flash Stopper, 13 Skull Barrier ($B0 his energy,
 * $BE-$BF not weapons: masked out).  A password gives exactly these: the
 * beaten bosses' weapons, the Marine with Toad, the Jet with Drill, the
 * Wire and the Balloon by its last group.
 * Stages ($22, $A9 bit n): 0 Bright, 1 Toad, 2 Drill, 3 Pharaoh, 4 Ring,
 * 5 Dust, 6 Dive, 7 Skull.
 * Castle ($AA): bits 0-3 Dr. Cossack's four stages won, 4-7 Dr. Wily's
 * ($22 = 8 + the first bit clear); 0 from the start, $0F Dr. Wily's
 * castle next, $7F the Wily Capsule's stage next. */
#ifndef MM4_MEGA_H
#define MM4_MEGA_H

#include "core/mm4_machine.h"

enum { MM4_MEGA_KIND_RM, MM4_MEGA_KIND_CASTLE };

#define MM4_MEGA_WEAPON_MASK 0x3FFEu

/* Power on (straight past the copyright, the story and the title), the
 * progress as a password would give it, then a Robot Master's show and
 * stage (kind RM, stage 0-7), or the castle (kind CASTLE: $A9 = $FF, the
 * castle's screen with $AA = castle's marks; m->castle's knob, set before,
 * applies).  Returns the stage ($22) for mm4_mega_run, -1 if nothing
 * started. */
int  mm4_mega_start(Mm4Machine *m, int kind, uint8_t stage, uint8_t beaten, uint32_t weapons, uint8_t castle);

/* The stages from there, back with m->mega_result set (or a fault). */
void mm4_mega_run(Mm4Machine *m);

uint8_t  mm4_mega_beaten(const Mm4Machine *m);    /* $A9 */
uint32_t mm4_mega_weapons(const Mm4Machine *m);   /* mm4_mega_start's layout */
uint8_t  mm4_mega_castle(const Mm4Machine *m);    /* $AA */

/* The stage select as it stands ($A9 = beaten), drawn in m by MM4's own
 * code (its io.frame sees each frame, the last is the picture), and left
 * a few frames into the select's loop. */
int  mm4_mega_select_picture(Mm4Machine *m, uint8_t beaten);

/* The Boss Gauntlet (docs/BOSS_GAUNTLET_PLAN.md): after mm4_machine_reset
 * (m->io set, m->log_drop = 1), Robot Master `stage` ($22: 0 Bright,
 * 1 Toad, 2 Drill, 3 Pharaoh, 4 Ring, 5 Dust, 6 Dive, 7 Skull) with every
 * weapon and utility full ($B1-$BD = $9C: the eight, Rush Coil, Jet,
 * Marine, the Wire, the Balloon), none beaten ($A9 = 0: he is there), the
 * knob m->boss_room on -- the stage starts in his room (mm4_game.c's
 * $C592/$C68B pokes; the same room after a death) -- with `hp` (1-28
 * units; $B0 = $80 | hp) from its first frame.  No boss show: the stage
 * start clears, uploads and draws everything it uses (mm4_game.c).  Returns
 * the stage, -1 on a bad argument or a fault; then mm4_mega_run, back with
 * m->mega_result == MM4_MEGA_WON when he is beaten (before the weapon's
 * screen).  The host watches mm4_gauntlet_dead each frame: $30 == 7 (his
 * death's timer; the stage start would retry the room with a life, $A1). */
int     mm4_gauntlet_start(Mm4Machine *m, uint8_t stage, uint8_t hp);
uint8_t mm4_gauntlet_hp(const Mm4Machine *m);          /* Mega Man's energy now, 0-28 */
uint8_t mm4_gauntlet_boss_hp(const Mm4Machine *m);     /* the boss's bar, 0-28 (0 before it is up) */
int     mm4_gauntlet_in_boss_room(const Mm4Machine *m);   /* 1 once the camera is in his room */
int     mm4_gauntlet_dead(const Mm4Machine *m);        /* $30 == 7 */

#endif /* MM4_MEGA_H */
