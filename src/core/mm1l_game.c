/* mm1l_game.c -- MM1's stage loop, lifted (docs/MM1_LIFT_PLAN.md, L2):
 * 5:915E _stage_loop (the pause, the capsules' refill, the scroll to the
 * next segment and its doors, the fall out of the screen), the segment
 * switches (5:9FDB, 7:CF23), the doors (7:D066-D106), Mega Man's death
 * (7:C219) and the stage clear (7:C05A).  Transcribed from the ROM with the
 * lsmmega disassembly's names, cited by bank:address. */
#include "core/mm1l_engine.h"

#include <setjmp.h>

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

void mm1l_run_weapons_trajectory(Mm1lMachine *m);        /* mm1l_weapons.c */
void mm1l_check_megaman_damaged(Mm1lMachine *m);
void mm1l_check_weapons_collision(Mm1lMachine *m);
void mm1l_explosion(Mm1lMachine *m);                     /* mm1l_objects.c */
int  mm1l_explosion_timer(Mm1lMachine *m);

void mm1l_flow(Mm1lMachine *m, int target)
{
    if (m->flow_jmp == NULL) { mm1l_fault(m, 0x050000u | (unsigned)target); }
    longjmp(*(jmp_buf *)m->flow_jmp, target);
}

/* 7:CD72 _special_blockset_index: the first special block record not
 * before the camera's screen ($8E). */
static void special_blockset_index(Mm1lMachine *m)
{
    uint8_t y = 0u;
    mm1l_bankswitch_stage(m);
    do {
        if (R(A_SPECIAL_BLOCKSETS + 2u + y) >= R(Z_SCREEN)) { break; }
        y = (uint8_t)(y + 6u);
    } while (y != 0u);
    R(Z_SPECIAL_BLOCKSET_INDEX) = y;
    mm1l_bankswitch_05(m);
}

/* 5:9498 _frozen_timer: a frame with everything held. */
static void frozen_timer(Mm1lMachine *m)
{
    ++R(A_OBJ_FROZEN);
    mm1l_short_frozen(m);
    mm1l_sprites(m);
    mm1l_unfrozen(m);
    mm1l_nmi_wait(m);
}

/* 5:9453 _refilling: a capsule taken ($AD: bit 7 the weapon's, the
 * amount): a unit every 4 frames (the sound every 8), the world held. */
static void refilling(Mm1lMachine *m, uint8_t a)
{
    uint8_t x = 0u;
    if (a & 0x80u) {
        x = R(Z_WEAPON);
        if (x == 0u) { goto skip; }
    }
    R(Z_TIMER) = (uint8_t)(R(Z_CAPSULE) & 0x7Fu);
    for (;;) {
        if ((R(Z_NMI_FRAME) & 3u) == 0u) {
            if ((R(Z_NMI_FRAME) & 7u) == 0u) { mm1l_track_queue(m, 0x18u); }   /* track_refill */
            if (R(Z_HP + x) == 0x1Cu) { goto skip; }
            ++R(Z_HP + x);
            if (--R(Z_TIMER) == 0u) { break; }
        }
        frozen_timer(m);
    }
    frozen_timer(m);
skip:
    R(Z_CAPSULE) = 0u;
    R(Z_JOY1) = 0u;
}

/* ---- the segment switch (5:9FDB, 7:CF23) ----------------------------------------- */

/* 7:CF23 _scrolling_up_down: a row of the screen being scrolled to
 * ($33, the row counter) into the update buffer ($1C = $40: 8 tiles
 * across and their attributes' half). */
static void up_down_loop(Mm1lMachine *m, uint8_t x, int d006, uint8_t y);

/* a map read through a pointer: below $8000 (off the map, or a stray
 * pointer), the PPU's registers mid-frame -- the value the ROM got is the
 * capture's (its P lines, 7:CFED / 7:D00D) */
static uint8_t map_rd(Mm1lMachine *m, uint16_t a)
{
    return a < 0x8000u ? mm1l_pread(m, a, MM1L_BANK_ADDR(7, 0xD00D)) : RD(a);
}

static void scrolling_up_down(Mm1lMachine *m)
{
    uint8_t vs = R(Z_VSCROLL), x, a;
    uint16_t scr;
    mm1l_bankswitch_stage(m);
    R(A_SCREEN_PPU_ADDR) = (uint8_t)(vs >> 4);
    a = (uint8_t)(vs << 3);
    R(A_SCREEN_PPU_ADDR + 1u) = (uint8_t)(a & 0x18u);
    R(A_SCREEN_PPU_ADDR + 1u) = (uint8_t)(((uint8_t)(a << 1) & 0xC0u) | R(A_SCREEN_PPU_ADDR + 1u));
    R(A_SCREEN_PPU_ADDR + 19u) = (uint8_t)((vs & 0xF8u) | 0xC0u);
    R(A_SCREEN_PPU_ADDR + 19u) = (uint8_t)(((vs & 3u) << 1) | R(A_SCREEN_PPU_ADDR + 19u));
    x = (R(Z_SCREEN) & 1u) ? 0x24u : 0x20u;
    R(A_SCREEN_PPU_ADDR) = (uint8_t)(x | R(A_SCREEN_PPU_ADDR));
    R(A_SCREEN_PPU_ADDR + 18u) = (uint8_t)(x | 3u);
    R(0x0C) = (uint8_t)(((vs >> 3) & 7u) | ((vs & 3u) << 4));
    scr = RD16((uint16_t)(0x8C30u + (uint8_t)(RD(0x8C00u + R(A_OBJ_SCREEN)) << 1)));
    R(0x04) = (uint8_t)(scr & 0xFFu);
    R(0x05) = (uint8_t)(scr >> 8);
    R(0x0D) = 0u;
    up_down_loop(m, 0u, 0, 0u);
}

/* 7:CF9C @mainloop and on: the row's two 32x32 blocks, 7:D057 the
 * attributes' flag; d006: entered at 7:D006 (an enemy id past the table,
 * its "routine" there: Z clear, Y its id x 2 -- the ROM runs on). */
void mm1l_scrolling_d006(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    up_down_loop(m, x, 1, y);
}

static void up_down_loop(Mm1lMachine *m, uint8_t x, int d006, uint8_t y)
{
    uint8_t a, t;
    if (d006) {
        ++y;                                           /* (BEQ not taken: INY) */
        goto enter;
    }
    for (;;) {
        uint8_t k0d, k0e, k05, k0c, sb, id;
        R(0x07) = 0u;
        k0d = R(0x0D);
        k0e = R(0x0E);
        k05 = R(0x05);
        k0c = R(0x0C);
        R(0x0D) = (uint8_t)((k0c & 0x38u) << 2);
        R(0x0E) = (uint8_t)((k0c & 7u) << 5);
        R(0x0C) = R(A_OBJ_SCREEN);
        sb = mm1l_special_blockset_collision(m, 0u);
        R(0x0C) = k0c;
        R(0x05) = k05;
        R(0x0E) = k0e;
        R(0x0D) = k0d;
        id = 0u;
        if (sb == 0x84u) {
            y = R(Z_STAGE);
            if (R(A_OBJ_SCREEN) == RD(0xCE49u + x)) {  /* (indexed by X, as the ROM does) */
                id = RD(0xCE31u + y);
            }
            if (id == 0u) { id = RD(0xCE3Du + y); }
        }
        if (id == 0u) { id = map_rd(m, (uint16_t)((R(0x04) | R(0x05) << 8) + R(0x0C))); }
        R(0x0F) = id;
        R(0x07) = (uint8_t)((R(0x07) << 2) | (id >> 6));   /* (ROL $07 twice: its 0) */
        R(0x07) = (uint8_t)(0x80u | R(0x07));
        y = (uint8_t)(id << 2);
        R(0x06) = 0u;
        if (R(Z_VSCROLL) & 4u) { ++y; }
    enter:
        R(0x0E) = 2u;
        do {
            t = (uint8_t)(map_rd(m, (uint16_t)((R(0x06) | R(0x07) << 8) + y)) << 2);
            R(A_SCREEN_PPU_ADDR + 2u + x) = t;
            R(A_SCREEN_PPU_ADDR + 10u + x) = (uint8_t)(t + 1u);
            R(A_SCREEN_PPU_ADDR + 3u + x) = (uint8_t)(t + 2u);
            R(A_SCREEN_PPU_ADDR + 11u + x) = (uint8_t)(t + 3u);
            x = (uint8_t)(x + 2u);
            y = (uint8_t)(y + 2u);
        } while (--R(0x0E) != 0u);
        R(A_SCREEN_PPU_ADDR + 20u) = (R(Z_VSCROLL) & 4u) ? 0xF0u : 0x0Fu;
        a = (uint8_t)(RD(0x8300u + R(0x0F)) & R(A_SCREEN_PPU_ADDR + 20u));
        R(A_SCREEN_PPU_ADDR + 21u + R(0x0D)) = a;
        R(0x0C) = (uint8_t)(R(0x0C) | 8u);
        if (++R(0x0D) == 2u) { break; }
    }
    R(Z_SCREEN_UPDATE) = 0x40u;
    R(A_SCREEN_PPU_ADDR + 20u) = (uint8_t)(R(A_SCREEN_PPU_ADDR + 20u) ^ 0xFFu);
    mm1l_bankswitch_05(m);
}

/* 5:9FDB _switch_scrolling: the camera slides to the next segment -- 63
 * or 64 frames sideways (Mega Man walked along, 1 or 1.$B0 a frame at the
 * edge), or 60 up or down (a row drawn each frame, Mega Man carried). */
static void switch_scrolling(Mm1lMachine *m)
{
    uint8_t x, y;
    R(Z_TILES_ADDRESS) = 0u;
    if (!(R(Z_SCROLL_END) & 1u)) {
        uint8_t a = 9u;
        if (R(A_OBJ_POINTER) != 9u) {
            R(A_OBJ_FRAMESET) = (uint8_t)(R(A_OBJ_FRAMESET) & 0x30u);
            a = 6u;
        }
        R(A_OBJ_POINTER) = a;
        x = (uint8_t)((uint8_t)(R(Z_SCROLL_END) - 1u) >> 1);
        R(Z_OBJECT_POINTER) = RD(0xA06Au + x);
        R(Z_TILES_20SIZE) = RD(0xA06Cu + x);
        if (R(A_OBJ_X) >= 0xE0u) {
            R(Z_OBJECT_POINTER) = RD(0xA06Eu + x);
            R(Z_TILES_20SIZE) = RD(0xA070u + x);
        }
        R(Z_SCREEN_X) = 0u;
        R(Z_SCREEN_Y) = 0u;
        y = RD(0xA066u + x);
        do {
            unsigned s = (unsigned)R(A_OBJ_X_FRAC) + R(Z_OBJECT_POINTER);
            R(A_OBJ_X_FRAC) = (uint8_t)s;
            R(A_OBJ_X) = (uint8_t)(R(A_OBJ_X) + R(Z_TILES_20SIZE) + (s >> 8));
            R(Z_SCREEN_X) = (uint8_t)(R(Z_SCREEN_X) + RD(0xA068u + x));
            mm1l_sprites(m);
            mm1l_sprites_tiles_set(m);
            mm1l_nmi_wait(m);
        } while (--y != 0u);
        R(A_OBJ_X) = 0x18u;
        R(Z_SCREEN_Y) = 0u;
        R(Z_SCREEN_X) = 0u;
        R(A_OBJ_POINTER) = 0u;
        R(A_OBJ_FRAMESET) = 0u;
        return;
    }
    x = (uint8_t)(R(Z_SCROLL_END) >> 1);
    R(Z_VSCROLL) = RD(0xA0CCu + x);
    R(Z_SCREEN_Y) = RD(0xA0D6u + x);
    for (;;) {
        unsigned s;
        mm1l_sprites(m);
        scrolling_up_down(m);
        mm1l_sprites_tiles_set(m);
        mm1l_nmi_wait(m);
        if (R(Z_TELEPORT) == 0u) {
            s = (unsigned)R(A_OBJ_Y_FRAC) + RD(0xA0D0u + x);
            R(A_OBJ_Y_FRAC) = (uint8_t)s;
            R(A_OBJ_Y) = (uint8_t)(R(A_OBJ_Y) + RD(0xA0D2u + x) + (s >> 8));
        }
        R(Z_SCREEN_Y) = (uint8_t)(R(Z_SCREEN_Y) + RD(0xA0D4u + x));
        R(Z_VSCROLL) = (uint8_t)(R(Z_VSCROLL) + RD(0xA0CEu + x));
        if ((R(Z_VSCROLL) & 0x80u) || R(Z_VSCROLL) == 0x3Cu) { break; }
    }
    R(0x1D) = 0u;
    R(Z_SCREEN_Y) = 0u;
    R(A_OBJ_Y_FRAC) = 0u;
    mm1l_sprites(m);
}

/* 7:D09B draw_mapdoor_common: door A's 32x32 blocks (the stage's $8F80
 * list: a count, then block and attribute pairs; the tiles $8F40, the
 * attributes $8F70) drawn one each 6 frames, the door's sound; the world
 * held. */
static void draw_mapdoor_common(Mm1lMachine *m, uint8_t a)
{
    uint8_t x;
    ++R(A_OBJ_FROZEN);
    mm1l_bankswitch_stage(m);
    mm1l_track_queue(m, 0x24u);                        /* track_door */
    x = a;
    R(Z_OBJECT_POINTER) = RD(0x8F80u + x);
    ++x;
    R(Z_TILES_ADDRESS) = x;
    do {
        uint8_t t;
        unsigned s;
        mm1l_bankswitch_stage(m);
        x = R(Z_TILES_ADDRESS);
        R(0x0D) = 0u;
        R(0x05) = R(A_OBJ_SCREEN);
        R(0x04) = RD(0x8F80u + x);
        ++x;
        R(Z_TILES_ADDRESS) = x;
        x = mm1l_xycoord_to_ppu_address(m);
        t = RD(0x8F80u + R(Z_TILES_ADDRESS));
        s = (unsigned)(uint8_t)(t << 2) + 0x40u + ((t >> 6) & 1u);
        R(0x06) = (uint8_t)s;
        R(0x07) = 0x8Fu;
        x = mm1l_update_16x16tiles_screen(m, x, 0u);
        (void)mm1l_attributes_to_ppu_address(m, x);
        x = R(Z_TILES_ADDRESS);
        R(A_SCREEN_ATTR_DATA) = RD(0x8F70u + RD(0x8F80u + x));
        ++x;
        R(Z_TILES_ADDRESS) = x;
        R(Z_SCREEN_UPDATE) = 1u;
        mm1l_sprites_timer(m, 6u);
    } while (--R(Z_OBJECT_POINTER) != 0u);
    mm1l_track_queue(m, 0xFEu);
    R(A_OBJ_FROZEN) = 0u;
    mm1l_bankswitch_05(m);
}

void mm1l_close_door(Mm1lMachine *m)                   /* 7:D092 */
{
    uint8_t x = R(Z_STAGE);
    if (x == 9u) { mm1l_bankswitch_05(m); return; }
    draw_mapdoor_common(m, RD(0xD087u + x));
}

/* ---- the scroll to the next segment (5:9207) --------------------------------------- */

static void run_screen_left(Mm1lMachine *m)
{
    uint8_t x = (uint8_t)(R(Z_END_LEFT) - 1u), a;
    int force;
    R(Z_END_RIGHT) = x;
    --R(Z_SCROLL_INDEX);
    a = (uint8_t)(mm1l_scrolling_set(m, R(Z_SCROLL_INDEX)) & 0x1Fu);
    R(Z_END_LEFT) = (uint8_t)(x - a);
    mm1l_init_enemies_special_blockset(m);
    mm1l_draw_entire_screen(m, R(Z_END_RIGHT));
    --R(A_OBJ_SCREEN);
    mm1l_init_sprites_index(m);
    force = R(Z_SCROLL_END) == 4u;
    if (force) { --R(Z_SCREEN); }
    switch_scrolling(m);
    if (!force) { --R(Z_SCREEN); }
    mm1l_nmi_wait(m);
    mm1l_draw_entire_screen(m, (uint8_t)(R(Z_END_RIGHT) - 1u));
    R(Z_SPECIAL_ENEMIES) = 0u;
    R(Z_OBJ_SCROLL_FLAG) = 1u;
}

static void run_screen_right(Mm1lMachine *m)
{
    uint8_t x, a, keep;
    int force, i;
    mm1l_init_enemies_special_blockset(m);
    x = (uint8_t)(R(Z_END_RIGHT) + 1u);
    keep = x;
    mm1l_draw_entire_screen(m, x);
    x = R(Z_STAGE);
    if (RD(0x9F02u + x) == R(A_OBJ_SCREEN)) {          /* the door into the boss's corridor */
        x = (uint8_t)(x << 4);
        for (i = 0; i < 0x10; ++i) { R(A_BG_PAL + (unsigned)i) = RD(0x9F0Du + (uint8_t)(x + i)); }
        mm1l_update_background_palette(m);
        R(Z_PAL_FLAG) = 2u;
        R(Z_FADE_RATE) = 0xAFu;
        draw_mapdoor_common(m, RD(0xD06Eu + R(Z_STAGE)));   /* 7:D066 _open_door_not_boss */
    }
    x = R(Z_STAGE);
    if (RD(0x9EF7u + x) == R(A_OBJ_SCREEN)) {          /* the door into the boss's room */
        draw_mapdoor_common(m, RD(0xD07Cu + R(Z_STAGE)));   /* 7:D074 _open_door_next_boss */
    }
    ++R(A_OBJ_SCREEN);
    mm1l_init_sprites_index(m);
    force = R(Z_SCROLL_END) == 4u;
    if (force) { ++R(Z_SCREEN); }
    switch_scrolling(m);
    if (!force) { ++R(Z_SCREEN); }
    mm1l_nmi_wait(m);
    mm1l_draw_entire_screen(m, (uint8_t)(R(Z_END_RIGHT) + 2u));
    ++R(Z_SCROLL_INDEX);
    a = mm1l_scrolling_set(m, R(Z_SCROLL_INDEX));
    if ((a & 0xE0u) == 0u) {                           /* the segment's end: the boss's room */
        mm1l_update_background_palette_alternative(m);
        R(Z_PAL_FLAG) = 0x48u;
        R(Z_BOSS_AI) = 1u;
        R(Z_TIMER) = 0x70u;
        R(Z_CURRENT_BOSS) = R(Z_STAGE);
        mm1l_track_queue(m, R(Z_STAGE) >= 6u ? 0x0Bu : 0x0Du);
        R(Z_FORCE_BITS) = RD(0x9380u + R(Z_STAGE));
        R(Z_FORCE_FLAG) = 0xA6u;
    }
    R(Z_END_LEFT) = (uint8_t)(a & 0x1Fu);
    R(Z_END_RIGHT) = (uint8_t)(keep + R(Z_END_LEFT));
    R(Z_END_LEFT) = keep;
    R(Z_SPECIAL_ENEMIES) = 0u;
    R(Z_JOY1) = 0u;
    R(Z_JOY1_FRAME) = 0u;
    R(Z_OBJ_SCROLL_FLAG) = 0x41u;
    if (R(Z_TELEPORT) != 0u) {
        R(A_OBJ_X) = 0x10u;
        R(A_OBJ_Y) = 0xB4u;
        R(A_OBJ_FLAG) = 0x41u;
        R(A_OBJ_POINTER) = 0u;
        R(A_OBJ_FRAMESET) = 0u;
        R(A_OBJ_TIMER) = 0u;
        R(Z_TELEPORT) = 0u;
    }
}

/* 5:942F _teleporting: Wily's teleporter -- Mega Man beamed out, the next
 * segment. */
static void teleporting(Mm1lMachine *m)
{
    mm1l_init_enemies_special_blockset(m);
    R(A_OBJ_POINTER) = 0x14u;
    R(A_OBJ_FRAMESET) = 0u;
    do {
        mm1l_sprites_timer(m, 1u);
    } while (R(A_OBJ_FRAMESET) != 0u);
    R(A_OBJ_Y) = 0xF8u;
    mm1l_sprites_timer(m, 1u);
    run_screen_right(m);
}

/* 5:9207 _run_scrolling: $26 set by the moves (1 up past the top, 2 the
 * right end, 3 down past the bottom, 4 the left end): on to the next
 * segment when the scroll data allows that way (5:938B/938F), a fall out
 * of the screen's bottom is a death. */
static void run_scrolling(Mm1lMachine *m)
{
    uint8_t a = R(Z_SCROLL_END), x;
    if (a == 1u) {
        if (R(Z_TELEPORT) != 0u) { teleporting(m); goto done; }
        if (!(R(A_OBJ_FLAG) & F_TEMPORARY)) { goto not_end_of_right; }
    }
    if (R(Z_SCREEN_X) != 0u) { goto not_end_of_right; }
    x = R(Z_SCREEN);
    if (x == R(Z_END_LEFT)) {
        a = mm1l_scrolling_set(m, (uint8_t)(R(Z_SCROLL_INDEX) - 1u));
        if (a & RD(0x938Bu + R(Z_SCROLL_END))) { run_screen_left(m); goto done; }
    }
    if (x == R(Z_END_RIGHT)) {
        a = mm1l_scrolling_set(m, R(Z_SCROLL_INDEX));
        if (a & RD(0x938Fu + R(Z_SCROLL_END))) { run_screen_right(m); goto done; }
    }
not_end_of_right:
    if (R(Z_SCROLL_END) == 3u) {
        R(Z_SCROLL_END) = 0u;
        R(A_OBJ_Y) = 0xF8u;
        mm1l_megaman_death(m);
    }
done:                                                  /* 5:9254 _update_screen_scrolling_done */
    R(Z_SCROLL_END) = 0u;
}

/* 5:915E _stage_loop */
/* MM1_BOSS_ROOM (the lift's own; the Boss Gauntlet's, as mm4_game.c's
 * $C592 pokes): after a stage start in the boss's room (MM1_START_SEG = its
 * last segment: MM1's own respawn there, through 7:C262 -- mm1l_front.c --
 * so his sprite set is loaded), the corridor's palette the walk-in set at
 * its door (run_screen_right's 5:9F0D, the fade rate), what 7:D0xx does as the scroll
 * reaches the segment's end -- the flash, the boss's arrival ($3E = 1), his
 * music -- the walk-in (the forced pads) left out; Mega Man's energy set.
 * tools/mm1l_knobs.lua pokes the same at 5:915E's first pass. */
void mm1l_boss_room_poke(Mm1lMachine *m)
{
    uint8_t st = R(Z_STAGE);
    int i;
    if (st < 6u && R(A_OBJ_SCREEN) > RD(0x9F02u + st)) {   /* past the door into his corridor: its */
        for (i = 0; i < 0x10; ++i) {                         /* palette, as 5:9F02's walk-in sets it */
            R(A_BG_PAL + (unsigned)i) = RD(0x9F0Du + (uint8_t)((st << 4) + (unsigned)i));
        }
        R(Z_FADE_RATE) = 0xAFu;
    }
    mm1l_update_background_palette_alternative(m);
    R(Z_PAL_FLAG) = 0x48u;
    R(Z_BOSS_AI) = 1u;
    R(Z_TIMER) = 0x70u;
    R(Z_CURRENT_BOSS) = R(Z_STAGE);
    mm1l_track_queue(m, R(Z_STAGE) >= 6u ? 0x0Bu : 0x0Du);
    R(Z_HP) = (uint8_t)m->knob_boss_room;
}

void mm1l_stage_clear(Mm1lMachine *m);                   /* mm1l_boss.c, 7:C05A */

void mm1l_stage_loop(Mm1lMachine *m)
{
    for (;;) {
        if (m->kill_boss && !m->ga.on && ++m->kill_count >= 240 &&   /* (the gates' harness: the stage won; a boss */
            (R(Z_BOSS_AI) == 0u || R(Z_BOSS_AI) >= 5u)) {  /*  arriving: once his bar is full) */
            m->kill_count = 0;
            mm1l_stage_clear(m);
        }
        uint8_t a;
        if (R(Z_CAPSULE) != 0u) { refilling(m, R(Z_CAPSULE)); }
        a = (uint8_t)(R(Z_JOY1_BITS) & 0x0Cu);
        if (a != 0u) {
            if (a & 0x04u) {                           /* 5:91CF _stage_loop_pause: Select */
                uint8_t stomp, running, water;
                mm1l_track_queue(m, 0x22u);            /* track_pause */
                R(Z_PAUSE) = 1u;
                stomp = R(Z_GUTS_STOMP);
                running = R(Z_RUNNING_TYPE);
                water = R(Z_WATER_DELAY);
                R(Z_GUTS_STOMP) = 0u;
                R(Z_RUNNING_TYPE) = 0u;
                R(Z_WATER_DELAY) = 0u;
                do {
                    frozen_timer(m);
                } while ((R(Z_JOY1_BITS) & 0x0Cu) == 0u);
                R(Z_WATER_DELAY) = water;
                R(Z_RUNNING_TYPE) = running;
                R(Z_GUTS_STOMP) = stomp;
                if (R(Z_JOY1_BITS) & 0x04u) { goto continue_loop; }
            }
            /* 5:916F _open_menu_on_pause: Start */
            if (R(Z_WEAPON_FIRING) != 0u) { goto firing; }
            mm1l_open_menu_store(m);                   /* 7:C3BF: the weapon menu (mm1l_menu.c) */
        continue_loop:
            R(A_OBJ_FLAG) = (uint8_t)((R(A_OBJ_FLAG) & 0xF0u) | F_COLLIDE_MAP);
        firing:
            R(Z_PAUSE) = 0u;
            R(A_OBJ_POINTER) = 0u;
        }
        /* 5:9187 _stage_loop_unpause */
        special_blockset_index(m);
        mm1l_megaman_on_stage(m);
        if (R(Z_RUNNING_TYPE) != 0u && R(Z_UNDO_RUNNING) == 0u) { mm1l_track_queue(m, 0x2Bu); }   /* track_jump_into_water */
        R(Z_UNDO_RUNNING) = R(Z_RUNNING_TYPE);
        if ((R(A_OBJ_FLAG) & 0x0Fu) != F_COLLIDE_MAP) {
            mm1l_run_weapons_trajectory(m);
            mm1l_run_bosses_ai(m);
            if (R(Z_MM_INVINC) != 0u) { --R(Z_MM_INVINC); }
            mm1l_check_megaman_damaged(m);
            mm1l_check_weapons_collision(m);
            mm1l_run_objects(m);
        }
        mm1l_find_enemies(m);
        mm1l_sprites(m);
        mm1l_unfrozen(m);
        mm1l_lag_place(m);                             /* 5:91C5: a lag in the sprites or before (the ROM's
                                                          sound-only NMI there: before the scroll's or a
                                                          death's sounds are queued) */
        if (R(Z_SCROLL_END) != 0u) { run_scrolling(m); }
        mm1l_ga_frame(m);                              /* (the win flow's view; off: nothing) */
        mm1l_nmi_wait(m);
    }
}

/* ---- Mega Man's death (7:C219) ---------------------------------------------------- */

void mm1l_megaman_death(Mm1lMachine *m)
{
    m->dying = 1;                                      /* (the host's watch) */
    mm1l_event(m, MM1L_EVT_DEATH, R(Z_STAGE));
    mm1l_track_queue(m, 0xFEu);
    mm1l_track_queue(m, 0xFFu);
    mm1l_clear_timer(m, 0x20u);
    mm1l_track_queue(m, 0x31u);                        /* track_megaman_death */
    R(Z_TILES_ADDRESS) = 0u;
    R(Z_OBJECT_POINTER) = 0x7Du;
    mm1l_explosion(m);
    R(Z_QUEUE_PTR) = 0u;
    R(A_OBJ_Y) = 0xF8u;
    R(Z_TIMER) = 0xC0u;
    while (mm1l_explosion_timer(m)) { }
    mm1l_nmi_disable(m);
    R(Z_GUTS_STOMP) = 0u;
    R(Z_FORCE_SCREEN_FLAG) = 0u;
    R(Z_MM_INVINC) = 0u;
    R(Z_RUNNING_TYPE) = 0u;
    R(Z_WATER_DELAY) = 0u;
    --R(Z_1UP);
    if (R(Z_1UP) & 0x80u) { mm1l_flow(m, MM1L_FLOW_GAME_OVER); }
    mm1l_tiles_init(m);
    mm1l_respawn_room(m);
}

/* 7:C262 (_megaman_death's tail): the checkpoint his screen ($0460) has
 * passed, the room he respawns in, its sprite set (CHR and palettes) and
 * on to the stage's start.  The Boss Gauntlet's MM1_BOSS_ROOM enters here
 * too (mm1l_front.c: MM1's own respawn in the boss's room, its sprites the
 * room's as a walk-in loads them). */
void mm1l_respawn_room(Mm1lMachine *m)
{
    uint8_t a, x, y;
    R(Z_CHECKPOINT) = 0u;
    R(Z_TILES_ADDRESS) = 0u;
    a = R(A_OBJ_SCREEN);
    x = R(Z_STAGE);
    if (a >= RD(0xC2D4u + x)) {                        /* past checkpoint 1's (2's) room */
        y = 0x0Cu;
        if (a >= RD(0xC2E0u + x)) { y = 0x18u; }
        R(Z_CHECKPOINT) = y;
        R(A_OBJ_SCREEN) = RD(0xC2EBu + (uint8_t)(y + R(Z_STAGE)));
        mm1l_init_sprites_index(m);
        do {
            mm1l_sprites_tiles_set(m);
            mm1l_init_object_tiles(m);
        } while (R(Z_TILES_ADDRESS) != 0x28u);
        mm1l_sprites_tiles_set(m);
        R(A_OBJ_PAL + 1u) = 0x2Cu;                     /* white_cyan, light_azure */
        R(A_OBJ_PAL + 2u) = 0x11u;
        mm1l_palette_update(m);
    }
    R(Z_JOY2_BITS) = 0u;
    mm1l_bankswitch_05(m);
    if (R(Z_CHECKPOINT) < 0x0Cu) { mm1l_flow(m, MM1L_FLOW_INIT_PALETTE); }
    if ((R(Z_STAGE) == 7u || R(Z_STAGE) == 9u) && R(Z_CHECKPOINT) >= 0x0Du) { mm1l_flow(m, MM1L_FLOW_INIT_PALETTE); }
    mm1l_flow(m, MM1L_FLOW_INIT_REGULAR);
}
