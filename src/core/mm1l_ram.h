/* mm1l_ram.h -- the names of MM1's RAM the lift uses (docs/MM1_LIFT_PLAN.md),
 * after the lsmmega disassembly's ram/ram.asm (third_party/mm1_lsmmega):
 * addresses only. */
#ifndef MM1L_RAM_H
#define MM1L_RAM_H

/* zero page */
#define Z_JOY1              0x14u   /* zjoy1_pressed: held (A $01 ... Right $80) */
#define Z_JOY2              0x15u
#define Z_JOY1_FRAME        0x16u   /* zjoy1_pressed_frame: last frame's */
#define Z_JOY2_FRAME        0x17u
#define Z_JOY1_BITS         0x18u   /* zjoy1_pressed_bits: newly pressed */
#define Z_JOY2_BITS         0x19u
#define Z_SCREEN_X          0x1Au   /* zscreen_xcoord */
#define Z_SCREEN            0x1Bu   /* zscreen */
#define Z_SCREEN_UPDATE     0x1Cu   /* zscreen_update_flag */
#define Z_SCREEN_Y          0x1Eu   /* zscreen_ycoord */
#define Z_NMI_WAIT          0x1Fu   /* znmi_wait: 0 while _nmi_wait waits */
#define Z_OBJ_SCREEN        0x20u   /* zobject_in_process_screen */
#define Z_OBJ_X             0x22u   /* zobject_in_process_xcoord */
#define Z_NMI_FRAME         0x23u   /* znmi_frame */
#define Z_OBJ_Y             0x25u
#define Z_END_LEFT          0x27u   /* zscreen_end_of_left */
#define Z_END_RIGHT         0x28u   /* zscreen_end_of_right */
#define Z_SCROLL_INDEX      0x29u   /* zscroll_direction_index */
#define Z_TSA_PTRS          0x2Au   /* ztsa_blockset_pointers, 3 bytes */
#define Z_OBJ_RAM_INDEX     0x2Fu   /* zobject_ram_index */
#define Z_STAGE             0x31u   /* zcurrent_stage */
#define Z_PAL_TYPE          0x34u   /* zpalette_update_type */
#define Z_PAL_ADDR          0x35u   /* zpalette_update_address, 2 bytes */
#define Z_PAL_FLAG          0x37u   /* zpalette_update_flag */
#define Z_PAL_ALT           0x38u   /* zpalette_update_alternative, 2 bytes */
#define Z_PAL_ORIG          0x3Au   /* zpalette_update_original, 2 bytes */
#define Z_TIMER             0x3Cu
#define Z_CLEAR_POINTS      0x3Du
#define Z_BOSS_AI           0x3Eu   /* zboss_ai_pointer */
#define Z_PAUSE             0x41u
#define Z_BANK              0x42u   /* zcurrent_bankswitch */
#define Z_QUEUE_PTR         0x45u   /* ztrack_queue_pointer */
#define Z_RANDOM            0x46u
#define Z_GUTS_STOMP        0x47u   /* zgutsman_stomp_timer */
#define Z_SPRITES_PTR       0x54u   /* zsprites_pointer */
#define Z_MM_INVINC         0x55u   /* zmegaman_invincibility_time */
#define Z_TILES_ADDRESS     0x59u   /* ztiles_address */
#define Z_OBJECT_POINTER    0x5Au   /* zobject_pointer */
#define Z_TILES_20SIZE      0x5Bu   /* ztiles_update_20size */
#define Z_GOT_WEAPON        0x5Du   /* zgot_weapon_flag */
#define Z_OBJ_TILES_SIZE    0x5Eu   /* zobject_tiles_update_size */
#define Z_WEAPON            0x5Fu   /* zcurrent_weapon */
#define Z_FORCE_FLAG        0x68u   /* zjoy1_force_pressed_flag */
#define Z_FORCE_BITS        0x69u
#define Z_HP                0x6Au   /* zmegaman_hp, then the weapons' 7 */
#define Z_SCORE             0x72u   /* 7 digits */
#define Z_ENEMIES_THREAD    0x7Bu   /* zenemies_screen_thread, 16 */
#define Z_UPDATE_OBJ_PAL    0x8Bu   /* zending_update_object_palette_index */
#define Z_ENEMIES_INDEX     0x8Cu
#define Z_OBJ_SCROLL_FLAG   0x8Du   /* zobjects_scrolling_flag */
#define Z_SPECIAL_ENEMIES   0x8Fu   /* zspecial_enemies_index */
#define Z_WATER_DELAY       0x95u
#define Z_ICE_X_FRAC        0x98u
#define Z_ICE_X             0x99u
#define Z_1UP               0xA6u   /* lives; bit 7: the game over screen */
#define Z_FADE_RATE         0xA7u   /* zmusic_fade_out_rate */
#define Z_CHECKPOINT        0xABu   /* zcheckpoint_pointer */
#define Z_CURRENT_BOSS      0xACu
#define Z_SCORE_BALL        0xAEu
#define Z_FORCE_SCREEN_X    0xB2u
#define Z_FORCE_SCREEN      0xB3u
#define Z_FORCE_SCREEN_FLAG 0xB4u
#define Z_STAGE_SELECT_FLAG 0xBCu
#define Z_PPU_MASK          0xFEu
#define Z_PPU_CTRL          0xFFu

/* the other pages */
#define A_OAM               0x0200u
#define A_SCREEN_PPU_ADDR   0x0300u /* ascreen_ppu_address */
#define A_SCREEN_PPU_DATA   0x0302u
#define A_SCREEN_ATTR_ADDR  0x0312u /* ascreen_ppu_attribute_address */
#define A_SCREEN_ATTR_DATA  0x0314u
#define A_OBJ_PPU_ADDR      0x0380u /* aobject_ppu_address */
#define A_OBJ_PPU_DATA      0x0382u
#define A_BG_PAL            0x03D0u /* abackground_palette_original */
#define A_OBJ_PAL           0x03E0u
#define A_BG_PAL_ALT        0x03F0u
#define A_OBJ_POINTER       0x0400u /* per slot, 32 slots */
#define A_OBJ_FLAG          0x0420u
#define A_OBJ_FRAMESET      0x0440u /* aobject_frameset_timer */
#define A_OBJ_SCREEN        0x0460u
#define A_OBJ_X             0x0480u
#define A_OBJ_X_FRAC        0x04A0u
#define A_OBJ_X_SPEED       0x04C0u
#define A_OBJ_X_SPEED_FRAC  0x04E0u
#define A_MOD_PTRS          0x057Cu /* amodulation_pointers */
#define A_TRACK_QUEUE       0x0580u
#define A_MAGNET_LEN        0x05A0u
#define A_MAGNET_TIMER      0x05B0u
#define A_OBJ_Y             0x0600u
#define A_OBJ_Y_FRAC        0x0620u
#define A_OBJ_TIMER         0x0640u
#define A_OBJ_Y_SPEED_FRAC  0x0660u
#define A_OBJ_Y_SPEED       0x0680u
#define A_OBJ_FROZEN        0x06A0u
#define A_OBJ_HP            0x06C0u
#define A_BOSS_HP           0x06C1u
#define A_OBJ_ID            0x06E0u
#define A_SPECIAL_BLOCKSETS 0x0720u /* ano_of_special_blockset, then the records */

#endif /* MM1L_RAM_H */
