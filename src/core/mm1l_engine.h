/* mm1l_engine.h -- the lifted MM1's stage engine, file to file
 * (docs/MM1_LIFT_PLAN.md, L2): the routines one file calls in another,
 * named after the lsmmega disassembly, cited by bank:address.  Routines
 * that return the 6502's carry return it (1 set). */
#ifndef MM1L_ENGINE_H
#define MM1L_ENGINE_H

#include "core/mm1l_machine.h"
#include "core/mm1l_ram.h"
#include "core/mm1l_stage.h"

/* The flow's targets (mm1l_front.c's chain; a JMP with the stack reset):
 * mm1l_flow longjmps there. */
enum {
    MM1L_FLOW_GAME_OVER = 1,          /* 5:9038 _game_over */
    MM1L_FLOW_BACK_TO_SELECT,         /* 5:905A _back_to_stage_select */
    MM1L_FLOW_STAGE_START,            /* 5:906A _stage_start */
    MM1L_FLOW_INIT_PALETTE,           /* 5:907E _init_palette_special_blockset */
    MM1L_FLOW_INIT_REGULAR,           /* 5:9081 _init_regular */
    MM1L_FLOW_STAGE_LOOP              /* 5:915E _stage_loop (a boss beaten) */
};
void mm1l_flow(Mm1lMachine *m, int target);

/* the flags of aobject_flag */
#define F_COLLIDE_MAP   0x01u
#define F_COLLIDE_MM    0x02u
#define F_COLLIDE_SHOT  0x04u
#define F_TEMPORARY     0x10u
#define F_INVISIBLE     0x20u
#define F_RIGHT         0x40u
#define F_HITTING       0x80u

/* more of the zero page (ram/ram.asm) */
#define Z_SCROLL_END        0x26u   /* zscroll_end_direction */
#define Z_LAST_Y            0x2Du   /* zlast_ycoord */
#define Z_LADDER_UPPER_X    0x2Eu
#define Z_LADDER_FLAG       0x30u
#define Z_VSCROLL           0x33u   /* zvertical_scrolling_coord */
#define Z_OBJ_X_SPEED       0x21u   /* zobject_in_process_xcoord_speed (the fraction) */
#define Z_OBJ_Y_SPEED       0x24u   /* zobject_in_process_ycoord_speed (the fraction) */
#define Z_BOSS_MOVE_STAGE   0x3Fu
#define Z_RANDOM_INT        0x40u
#define Z_BOSS_OBJ_FLAG     0x43u
#define Z_BOSS_MOVE_TIMER   0x44u
#define Z_BOSS_COORD_SPEED_FRAC 0x48u
#define Z_BOSS_COORD_SPEED  0x49u
#define Z_HIT_ATTR          0x53u   /* zhit_objects_attributes */
#define Z_BOSS_INVINC       0x56u
#define Z_WEAPON_FIRING     0x60u
#define Z_WEAPON_TIMER      0x61u
#define Z_MAGNET_BEAM       0x71u
#define Z_SPRITES_TILES_PAL 0x7Au
#define Z_SPECIAL_BLOCKSET_INDEX 0x8Eu
#define Z_SPECIAL_ENEMIES_ID    0x90u
#define Z_SPECIAL_ENEMIES_TIMER 0x91u
#define Z_SPAWN_TILES_SIZE  0x92u
#define Z_SPAWN_TILES_INDEX 0x93u
#define Z_RUNNING_TYPE      0x94u
#define Z_ICE_FLAG          0x96u
#define Z_ICE_TOWARD        0x97u
#define Z_FOOT_HOLDER_INDEX 0x9Au
#define Z_ENTIRE_TOWARD     0x9Bu
#define Z_ALT_X_SPEED_FRAC  0x9Cu
#define Z_ALT_X_SPEED       0x9Du
#define Z_CUR_FOOT_HOLDER   0x9Eu
#define Z_CAPSULE           0xADu
#define Z_TELEPORT          0xB0u
#define Z_UNDO_RUNNING      0xB1u
#define Z_UNDO_CLEAR_POINTS 0xB5u
#define Z_STAGE_CLEAR       0xBBu
#define Z_ENDING_SCREEN     0xBFu
#define A_HITTING_THREAD    0x0590u /* aenemies_hitting_thread (slot - $10) */
#define A_MAGNET_X          0x05C0u
#define A_MAGNET_SCREEN     0x05D0u
#define A_MAGNET_Y          0x05F0u
#define A_FOOT_SCREEN       0x0700u
#define A_FOOT_X            0x0708u
#define A_FOOT_Y            0x0710u
#define A_FOOT_FLAG         0x0718u
#define A_SB_TYPE   0x0721u   /* aspecial_blockset_type (6-byte records) */
#define A_SB_SCREEN 0x0722u
#define A_SB_X1     0x0723u
#define A_SB_Y1     0x0724u
#define A_SB_X2     0x0725u
#define A_SB_Y2     0x0726u

/* ---- mm1l_physics.c: moving and colliding (5:988F-9F9E, 7:CB6F-CD6E, 7:D790-D81A) ---- */
uint8_t mm1l_check_special_or_tsa(Mm1lMachine *m);        /* 7:CCB7 */
uint8_t mm1l_ycoord_collision_bg(Mm1lMachine *m);         /* 7:CB6F */
void    mm1l_check_tsa_collision(Mm1lMachine *m);         /* 7:CBDE */
uint8_t mm1l_xcoord_collision_bg(Mm1lMachine *m);         /* 7:CC2D */
void    mm1l_bosses_rightward(Mm1lMachine *m, uint8_t x); /* 5:9DF1 (5:9DEF: X = $2F) */
void    mm1l_bosses_leftward(Mm1lMachine *m, uint8_t x);  /* 5:9E6F (5:9E6D) */
void    mm1l_objects_screen_moving(Mm1lMachine *m);       /* 5:988F */
void    mm1l_objects_screen_moving_done(Mm1lMachine *m);  /* 5:98D8 */
int     mm1l_objects_vertical_moving(Mm1lMachine *m);     /* 5:9BC4 */
int     mm1l_objects_run_ycoord(Mm1lMachine *m, uint8_t x);   /* 5:9CA1 */
void    mm1l_ice_tsa_move(Mm1lMachine *m);                /* 5:9CE7 */
void    mm1l_write_special_xspeed_common(Mm1lMachine *m, uint8_t x, uint8_t y);   /* 7:C55D */
void    mm1l_write_special_xspeed(Mm1lMachine *m, uint8_t x);  /* 7:C53D */

/* ---- mm1l_stage.c ---- */
void    mm1l_objects_scrolling_left_common(Mm1lMachine *m);   /* 5:9FB3 */
void    mm1l_objects_scrolling_right(Mm1lMachine *m);     /* 5:9F6D */
void    mm1l_objects_scrolling_left(Mm1lMachine *m);      /* 5:9F9E */
void    mm1l_update_stage_screen(Mm1lMachine *m);         /* 7:CDE8 */
uint8_t mm1l_special_blockset_collision(Mm1lMachine *m, uint8_t y);   /* 7:CD8A */
uint8_t mm1l_special_blockset_collision_y(Mm1lMachine *m, uint8_t y, uint8_t *yo);
void    mm1l_draw_entire_screen(Mm1lMachine *m, uint8_t a);   /* 5:A0D8 */
uint8_t mm1l_scrolling_set(Mm1lMachine *m, uint8_t y);    /* 7:C613 */
void    mm1l_init_enemies_special_blockset(Mm1lMachine *m);   /* 5:A105 */
void    mm1l_checkpoint_ycoord(Mm1lMachine *m);           /* 7:C4E0 */
void    mm1l_replace_special_blockset(Mm1lMachine *m, uint8_t a);  /* 7:C625 */
void    mm1l_fire_block_frozen(Mm1lMachine *m, uint8_t a);         /* 7:C63F */
void    mm1l_fire_block_restored(Mm1lMachine *m);                  /* 7:C64A */
uint8_t mm1l_xycoord_to_ppu_address(Mm1lMachine *m);      /* 7:CE9A */
uint8_t mm1l_update_16x16tiles_screen(Mm1lMachine *m, uint8_t x, uint8_t y);   /* 7:CED7 */
uint8_t mm1l_attributes_to_ppu_address(Mm1lMachine *m, uint8_t x);            /* 7:CF06 */

/* ---- mm1l_objects.c: the object helpers of the fixed bank ---- */
int     mm1l_check_object(Mm1lMachine *m, uint8_t *x);    /* 7:C576: carry clear = a free slot at *x */
int     mm1l_check_object_type(Mm1lMachine *m, uint8_t a, uint8_t *x);  /* 7:C586 */
int     mm1l_check_enemies(Mm1lMachine *m, uint8_t *x);   /* 7:F516 */
void    mm1l_object_speed_init(Mm1lMachine *m, uint8_t x, uint8_t y);   /* 7:F533 */
int     mm1l_generate_object(Mm1lMachine *m, uint8_t a, uint8_t *x);    /* 7:F663: carry clear = made */
void    mm1l_generate_object_common(Mm1lMachine *m, uint8_t a, uint8_t x);  /* 7:F67B */
uint8_t mm1l_enemies_face_to_megaman(Mm1lMachine *m, uint8_t x);        /* 7:F63B */
uint8_t mm1l_random_integer(Mm1lMachine *m, uint8_t a);   /* 7:C5A0 */
void    mm1l_short_frozen(Mm1lMachine *m);                /* 7:C465 */
void    mm1l_unfrozen(Mm1lMachine *m);                    /* 7:D46A */
void    mm1l_sprites_timer(Mm1lMachine *m, uint8_t a);    /* 7:D109 */
void    mm1l_clear_timer(Mm1lMachine *m, uint8_t a);      /* 7:D116 */
void    mm1l_init_sprites_index(Mm1lMachine *m);          /* 7:C658 */
void    mm1l_sprites_tiles_set(Mm1lMachine *m);           /* 7:C6C4 */
void    mm1l_score_addition(Mm1lMachine *m);              /* 7:D440 */
void    mm1l_run_objects(Mm1lMachine *m);                 /* 5:98EA */
void    mm1l_find_enemies(Mm1lMachine *m);                /* 7:D896 */
void    mm1l_spawn_tiles(Mm1lMachine *m);                 /* 7:C666 */
int     mm1l_create_explosion_object(Mm1lMachine *m, uint8_t x, uint8_t y);   /* 7:F841 */
int     mm1l_create_explosion_object_common(Mm1lMachine *m, uint8_t x);       /* 7:F853 */
void    mm1l_div_to_constants(Mm1lMachine *m, uint8_t a, uint8_t x, uint8_t y);   /* 7:C5AC (mm1l_enemies.c) */
int     mm1l_check_collide_megaman(Mm1lMachine *m, uint8_t x);                  /* 7:C9BE (mm1l_weapons.c) */
void    mm1l_shoot_with_255fraction_speed(Mm1lMachine *m, uint8_t x, int c);    /* 7:F8C6 (mm1l_boss.c) */
void    mm1l_special_blockset_fragment(Mm1lMachine *m, uint8_t x, uint8_t y);  /* 7:F7E2 (mm1l_weapons.c) */
void    mm1l_super_arm_collision_common(Mm1lMachine *m, uint8_t x);            /* 5:A335 (mm1l_weapons.c) */

/* ---- wide spawn (m->wide_spawn, mm1l_machine.h; mm1l_objects.c): 0 never asks ---- */
long    mm1l_wide_sx(const Mm1lMachine *m, uint8_t x);    /* slot x's X less the camera's, 16-bit */
int     mm1l_wide_off(const Mm1lMachine *m, uint8_t x);   /* ... outside [-W, 256 + W): deleted */

/* ---- mm1l_player.c: Mega Man (5:94A8-987B) ---- */
void    mm1l_megaman_on_stage(Mm1lMachine *m);            /* 5:94A8 */
void    mm1l_change_direction(Mm1lMachine *m);            /* 5:987B */

/* ---- mm1l_game.c: the stage loop, scrolling, deaths, the stage clear ---- */
void    mm1l_stage_loop(Mm1lMachine *m);                  /* 5:915E, never returns */
void    mm1l_megaman_death(Mm1lMachine *m);               /* 7:C219, never returns */
void    mm1l_respawn_room(Mm1lMachine *m);                /* 7:C262 (_megaman_death's tail) */
void    mm1l_boss_room_poke(Mm1lMachine *m);              /* MM1_BOSS_ROOM (the lift's own) */
void    mm1l_scrolling_d006(Mm1lMachine *m, uint8_t x, uint8_t y);   /* 7:D006 entered (an enemy id past its table) */

void    mm1l_ending_to_stage_select(Mm1lMachine *m);      /* 7:C10C (mm1l_boss.c), never returns */
void    mm1l_enemies_explosion(Mm1lMachine *m);           /* 5:AEFD (mm1l_enemies.c) */
void    mm1l_enemies_palette_alternate(Mm1lMachine *m, uint8_t x);   /* 7:F3BD (mm1l_enemies.c) */
void    mm1l_update_distance_speed(Mm1lMachine *m, uint8_t x);       /* 7:F628 (mm1l_enemies.c) */
void    mm1l_generate_wily_machine_1_phase_2(Mm1lMachine *m);   /* 7:F28E (mm1l_boss.c), never returns */

/* ---- mm1l_boss.c: the Boss Gauntlet's win flow (m->ga, ga_flow.h; off: nothing) ---- */
void    mm1l_ga_beaten(Mm1lMachine *m);                   /* 7:CA2D */
void    mm1l_ga_exit(Mm1lMachine *m);                     /* 7:CA7B */
void    mm1l_ga_kill_shot(Mm1lMachine *m);                /* 5:A298 */
void    mm1l_ga_taken(Mm1lMachine *m);                    /* 7:C05A */
void    mm1l_ga_frame(Mm1lMachine *m);                    /* the stage loop's pass (the flow's view) */

/* ---- mm1l_ending.c: the ending and credits ---- */
void    mm1l_ending(Mm1lMachine *m);                      /* 6:AB00, never returns */

/* ---- mm1l_menu.c: the weapon menu ---- */
void    mm1l_open_menu_store(Mm1lMachine *m);             /* 7:C3BF-C3FF, 6:B0CB */

#endif /* MM1L_ENGINE_H */
