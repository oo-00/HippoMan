/* mm5_mega.h -- the Mega Game's Mega Man 5 entries (docs/MM1_PORT_PLAN.md,
 * M9; MM3's are mm3_mega_* in mm3_front.c): the lifted MM5 run nested from
 * the Mega Game's select, and back.
 *
 * Progress as MM5's password keeps it:
 *   beaten   $6E, bit n = stage $26 n: 0 Gravity, 1 Wave, 2 Stone, 3 Gyro,
 *            4 Star, 5 Charge, 6 Napalm, 7 Crystal Man.
 *   weapons  bits 0-11: $B1+n owned (bit 7; granted full, $9C): the eight
 *            masters' ($B1-$B8), Rush's and the others' ($B9-$BB; $BA Rush
 *            Coil, always his), Beat ($BC); bits 16-23: $6D, Beat's letters
 *            (all eight: Beat's his, $BC).
 *   castle   $6F: bits 0-3 Proto Man's castle's stages won ($26 8-$0B),
 *            bits 4-7 Dr. Wily's ($0C-$0F).
 * The core's hooks are flag checks on m->mega / mega_picture / kill_boss
 * (mm5_front.c, mm5_game.c, mm5_after.c, mm5_ending.c). */
#ifndef MM5_MEGA_H
#define MM5_MEGA_H

#include "core/mm5_machine.h"

enum { MM5_MEGA_KIND_RM, MM5_MEGA_KIND_CASTLE };

/* Power on (past the copyright, the story and the title: the PPU as the
 * select finds it), the progress, then a Robot Master's pick (stage 0-7:
 * MM5's own select picks his cell, flashes, his show) or the castle (kind
 * CASTLE: all eight beaten; Proto Man's castle's map with `castle`, or
 * Wily's once Proto Man's four are won).  Returns the stage ($26) for
 * mm5_mega_run, -1 if nothing started. */
int  mm5_mega_start(Mm5Machine *m, int kind, uint8_t stage, uint8_t beaten, uint32_t weapons, uint8_t castle);
/* The game from the stage on, back with m->mega_result set (MM5_MEGA_*;
 * NONE: a fault). */
void mm5_mega_run(Mm5Machine *m);
uint8_t  mm5_mega_beaten(const Mm5Machine *m);
uint32_t mm5_mega_weapons(const Mm5Machine *m);
uint8_t  mm5_mega_castle(const Mm5Machine *m);
/* The stage select with `beaten`, drawn by MM5's code (io.frame sees each
 * frame; the last is the picture: a few frames into the select's loop). */
int  mm5_mega_select_picture(Mm5Machine *m, uint8_t beaten);

/* ---- the boss gauntlet (docs/BOSS_GAUNTLET_PLAN.md) ----------------------------
 * After mm5_machine_reset (m->io set, m->log_drop = 1): power on, every weapon
 * full (the eight masters', Rush Coil/Jet, Beat: $B1-$BC = $9C, $6D = $FF),
 * nothing beaten ($6E = 0: the boss is there), then Robot Master `stage`
 * ($26 order: 0 Gravity, 1 Wave, 2 Stone, 3 Gyro, 4 Star, 5 Charge, 6 Napalm,
 * 7 Crystal Man) picked with no select and no show; the boss-room knob
 * (m->boss_room: the stage's start draws his room, mm5_boss_rooms) and his
 * energy `hp` (1-28; $B0 = $80 | hp from the room's first free frame; 0 or
 * over 28: full) once.  Returns the stage, -1 if nothing started.  Then
 * mm5_mega_run: back with m->mega_result MM5_MEGA_WON when the boss is
 * beaten (his victory's end, before the weapon screen), QUIT after a
 * GAME OVER's STAGE SELECT.  The death the host watches each frame:
 * $30 == 7 (the ROM's death state, the boss room's too). */
int     mm5_gauntlet_start(Mm5Machine *m, uint8_t stage, uint8_t hp);
uint8_t mm5_gauntlet_hp(const Mm5Machine *m);          /* his energy now, 0-28 ($B0 & $7F) */
uint8_t mm5_gauntlet_boss_hp(const Mm5Machine *m);     /* the boss's bar, 0-28 ($0450 of slot $56; 0 till it is on) */
int     mm5_gauntlet_in_boss_room(const Mm5Machine *m);   /* 1: the camera in the stage's boss room ($F9, $29) */

#endif /* MM5_MEGA_H */
