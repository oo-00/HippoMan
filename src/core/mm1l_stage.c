/* mm1l_stage.c -- MM1's stage start, lifted (docs/MM1_LIFT_PLAN.md, L1):
 * 5:9081 _init_regular (the stage's first two screens drawn, the special
 * blocks, the music, READY, Mega Man beamed down) and the screen drawing it
 * shares with the scrolling (7:CDE8 _update_stage_screen).  Transcribed
 * from the ROM with the lsmmega disassembly's names, cited by bank:address;
 * the stage's tables are its bank's ($8000 the 32x32 blocks, $8300 their
 * attributes, $8C00 the screens' ids, $8C30 the screens, $8C71 the scroll
 * segments). */
#include "core/mm1l_engine.h"
#include "core/mm1l_ram.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define WR(a, v)  mm1l_wr(m, (uint16_t)(a), (uint8_t)(v))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

#define Z_ENDING_SCREEN_FLAG 0xBFu

/* 7:CD8A _special_blockset_collision: the special block (appearing blocks,
 * Guts Man's lifts, doors...: $0720's records from Y) at screen $0C, x $0D,
 * y $0E: its type ($80 set for Mega Man), 1 for another object (0 for a
 * type 4), or 0. */
uint8_t mm1l_special_blockset_collision(Mm1lMachine *m, uint8_t y)
{
    uint8_t yo;
    return mm1l_special_blockset_collision_y(m, y, &yo);
}

/* (the same, with the record's index -- the ROM's Y -- in *yo) */
uint8_t mm1l_special_blockset_collision_y(Mm1lMachine *m, uint8_t y, uint8_t *yo)
{
    *yo = y;
    if (R(Z_FORCE_FLAG) != 0u) { return 0u; }
    do {
        uint8_t a;
        if (R(A_SB_TYPE + y) == 0u) { goto next; }
        a = R(A_SB_SCREEN + y);
        if (a != R(0x0C)) {
            if (a < R(0x0C)) { goto next; }
            return 0u;
        }
        a = R(A_SB_X1 + y);
        if (a != R(0x0D) && a > R(0x0D)) { goto next; }
        a = R(A_SB_X2 + y);
        if (a != 0u && a <= R(0x0D)) { goto next; }
        a = R(A_SB_Y1 + y);
        if (a != R(0x0E) && a > R(0x0E)) { goto next; }
        a = R(A_SB_Y2 + y);
        if (a != 0u && a <= R(0x0E)) { goto next; }
        *yo = y;
        if (R(Z_OBJ_RAM_INDEX) == 0u) { return (uint8_t)(R(A_SB_TYPE + y) | 0x80u); }
        return R(A_SB_TYPE + y) == 4u ? 0u : 1u;
    next:
        y = (uint8_t)(y + 6u);
        *yo = y;
    } while (y != 0u);
    return 0u;
}

/* 7:CE9A _xycoord_to_ppu_address: the 32x32 block $04 (bits 5-7 x, 0-4
 * y... in 8-pixel rows) of screen $05 as a nametable address, into the
 * update buffer at X ($0300, $15 bytes an entry); $09 the attribute
 * table's page.  Returns X + 2. */
uint8_t mm1l_xycoord_to_ppu_address(Mm1lMachine *m)
{
    uint8_t x = 0x20u, y = 0x23u, a, lo;
    if (R(0x05) & 1u) {
        x = 0x24u;
        y = 0x27u;
    }
    R(0x10) = x;
    R(0x09) = y;
    a = (uint8_t)(R(0x04) & 0x1Fu);
    R(0x07) = (uint8_t)(a >> 3);                       /* ASL x4, ROL; ASL, ROL */
    R(0x06) = (uint8_t)(a << 5);
    lo = (uint8_t)(((R(0x04) & 0xE0u) >> 3) | R(0x06));
    x = R(0x0D);
    R(A_SCREEN_PPU_ADDR + 1u + x) = lo;
    R(A_SCREEN_PPU_ADDR + x) = (uint8_t)(R(0x10) | R(0x07));
    return (uint8_t)(x + 2u);
}

/* 7:CED7 _update_16x16tiles_screen: the block's four 16x16 tiles (ids at
 * ($06),Y; each id N the tiles 4N-4N+3) into the buffer at X, as two
 * columns of 2 x 2.  Returns X. */
uint8_t mm1l_update_16x16tiles_screen(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    uint16_t p = (uint16_t)(R(0x06) | R(0x07) << 8);
    R(0x0E) = 2u;
    do {
        R(0x0F) = 2u;
        do {
            uint8_t a = (uint8_t)(RD(p + y) << 2);
            R(A_SCREEN_PPU_DATA - 2u + x) = a;
            R(A_SCREEN_PPU_DATA - 1u + x) = (uint8_t)(a + 1u);
            R(A_SCREEN_PPU_DATA + 2u + x) = (uint8_t)(a + 2u);
            R(A_SCREEN_PPU_DATA + 3u + x) = (uint8_t)(a + 3u);
            x = (uint8_t)(x + 2u);
            ++y;
        } while (--R(0x0F) != 0u);
        x = (uint8_t)(x + 4u);
    } while (--R(0x0E) != 0u);
    return x;
}

/* 7:CF06 _attributes_to_ppu_address: the block's attribute byte's address
 * into the buffer at X.  Returns X + 2. */
uint8_t mm1l_attributes_to_ppu_address(Mm1lMachine *m, uint8_t x)
{
    R(0x08) = (uint8_t)(R(0x04) >> 5);                 /* ROL x4 (the carry in lands in bit 3), AND #7 */
    R(A_SCREEN_PPU_ADDR + 1u + x) = (uint8_t)(((R(0x04) << 1) & 0x38u) | R(0x08) | 0xC0u);
    R(A_SCREEN_PPU_ADDR + x) = R(0x09);
    return (uint8_t)(x + 2u);
}

/* 7:CDE8 _update_stage_screen: 32x32 block $04 of screen $05 into the
 * update buffer at $0D (its address, 16 tiles, its attribute), counted in
 * $1C; a special room's removed special blocks drawn as its blank block. */
void mm1l_update_stage_screen(Mm1lMachine *m)
{
    uint8_t x, y, id, keep0c, keep0d, keep0e, keep05;
    mm1l_bankswitch_stage(m);
    ++R(Z_SCREEN_UPDATE);
    x = mm1l_xycoord_to_ppu_address(m);
    keep0c = R(0x0C);
    keep0d = R(0x0D);
    keep0e = R(0x0E);
    keep05 = R(0x05);
    R(0x0C) = R(0x05);
    R(0x0D) = (uint8_t)(R(0x04) & 0xE0u);
    R(0x0E) = (uint8_t)((R(0x04) & 0x1Fu) << 3);
    y = mm1l_special_blockset_collision(m, 0u);
    R(0x05) = keep05;
    R(0x0E) = keep0e;
    R(0x0D) = keep0d;
    R(0x0C) = keep0c;
    if (y == 0x84u) {
        y = R(Z_STAGE);
        if (R(0x05) == RD(0xCE49u + y)) {
            id = RD(0xCE31u + y);                      /* special_room_16x16tiles_id_table */
            if (id != 0u) { goto have_id; }
        }
        id = RD(0xCE3Du + y);                          /* not_special_room_16x16tiles_id_table */
        if (id != 0u) { goto have_id; }
    }
    {                                                  /* 7:CE58 _no_special_blockset_remove */
        uint16_t scr = RD16((uint16_t)(0x8C30u + (uint8_t)(RD(0x8C00u + R(0x05)) << 1)));
        R(0x06) = (uint8_t)(scr & 0xFFu);
        R(0x07) = (uint8_t)(scr >> 8);
        uint16_t a = (uint16_t)(scr + (R(0x04) >> 2));
        id = a < 0x8000u ? mm1l_pread(m, a, MM1L_BANK_ADDR(7, 0xCE6E))   /* past the map: the PPU's registers */
                         : RD(a);
    }
have_id:
    R(0x07) = (uint8_t)(0x80u | (id >> 6));            /* the block's tiles at $8000 + 4N */
    R(0x06) = 0u;
    x = mm1l_update_16x16tiles_screen(m, x, (uint8_t)(id << 2));
    x = mm1l_attributes_to_ppu_address(m, x);
    R(A_SCREEN_PPU_ADDR + x) = RD(0x8300u + id);       /* stage_tsa_attributes */
    ++x;
    R(0x0D) = x;
    mm1l_bankswitch_05(m);
}

/* 5:9FB3 _objects_scrolling_left_common: $0C steps of the block index
 * $04/$05 leftward from where it is, each 32x32 block on the way (every
 * fourth) drawn -- not before the scroll segment's left end ($27). */
void mm1l_objects_scrolling_left_common(Mm1lMachine *m)
{
    do {
        if (R(0x05) & 0x80u) { return; }
        if (R(0x05) < R(Z_END_LEFT)) { return; }
        if ((R(0x04) & 3u) == 0u) {
            if (!(R(0x04) & 0x10u) || R(Z_ENDING_SCREEN_FLAG) == 0u) { mm1l_update_stage_screen(m); }
        }
        if (R(0x04) == 0u) { --R(0x05); }
        --R(0x04);
    } while (--R(0x0C) != 0u);
}

/* 5:9F6D _objects_scrolling_right: the camera moved right $0C pixels: the
 * blocks it uncovers (from Mega Man's x on the next screen) drawn, not
 * past the segment's right end ($41: the enemies' test rightward). */
void mm1l_objects_scrolling_right(Mm1lMachine *m)
{
    R(Z_OBJ_SCROLL_FLAG) = 0x41u;
    R(Z_SCREEN_UPDATE) = 0u;
    R(0x0D) = 0u;
    R(0x05) = (uint8_t)(R(A_OBJ_SCREEN) + 1u);
    R(0x04) = R(A_OBJ_X);
    do {
        if (R(0x05) > R(Z_END_RIGHT)) { return; }
        if ((R(0x04) & 3u) == 0u) { mm1l_update_stage_screen(m); }
        if (++R(0x04) == 0u) { ++R(0x05); }
    } while (--R(0x0C) != 0u);
}

/* 5:9F9E _objects_scrolling_left: moved left: from the screen before. */
void mm1l_objects_scrolling_left(Mm1lMachine *m)
{
    R(Z_OBJ_SCROLL_FLAG) = 1u;
    R(Z_SCREEN_UPDATE) = 0u;
    R(0x0D) = 0u;
    R(0x05) = (uint8_t)(R(A_OBJ_SCREEN) - 1u);
    R(0x04) = R(A_OBJ_X);
    mm1l_objects_scrolling_left_common(m);
}

/* 5:A0D8 _draw_entire_screen: screen A, block by block from its right
 * end, two blocks each pass -- through the NMI with NMIs on, straight to
 * the PPU with them off. */
void mm1l_draw_entire_screen(Mm1lMachine *m, uint8_t a)
{
    R(0x05) = a;
    R(0x04) = 0xFFu;
    R(Z_OBJ_RAM_INDEX) = 0u;
    do {
        R(0x0D) = 0u;
        R(Z_SCREEN_UPDATE) = 0u;
        R(0x0C) = 8u;
        mm1l_objects_scrolling_left_common(m);
        if (R(Z_PPU_CTRL) & 0x80u) {
            mm1l_nmi_wait(m);
        } else {
            mm1l_screen_update(m);
        }
    } while (R(0x04) != 0xFFu);
}

/* 7:C613 _scrolling_set: the scroll segment Y's byte (count | direction). */
uint8_t mm1l_scrolling_set(Mm1lMachine *m, uint8_t y)
{
    uint8_t a = 0u;
    mm1l_bankswitch_stage(m);
    if (!(y & 0x80u)) { a = RD(0x8C71u + y); }
    mm1l_bankswitch_05(m);
    return a;
}

/* 7:C625 _replace_special_blockset: record A's type ($0C); its middle
 * into $0C/$0D. */
void mm1l_replace_special_blockset(Mm1lMachine *m, uint8_t a)
{
    mm1l_bankswitch_stage(m);
    R(A_SB_TYPE + a) = R(0x0C);
    R(0x0C) = (uint8_t)(R(A_SB_X1 + a) | 0x08u);
    R(0x0D) = (uint8_t)(R(A_SB_Y1 + a) | 0x0Bu);
    mm1l_bankswitch_05(m);
}

/* 7:C63F _fire_block_frozen: record $0C's top at A. */
void mm1l_fire_block_frozen(Mm1lMachine *m, uint8_t a)
{
    mm1l_bankswitch_stage(m);
    R(A_SB_Y1 + R(0x0C)) = a;
    mm1l_bankswitch_05(m);
}

/* 7:C64A _fire_block_restored: record $0C's top back. */
void mm1l_fire_block_restored(Mm1lMachine *m)
{
    mm1l_bankswitch_stage(m);
    R(A_SB_Y1 + R(0x0C)) = R(A_SB_Y2 + R(0x0C));
    mm1l_bankswitch_05(m);
}

/* 5:A105 _init_enemies_special_blockset: the object slots 1-32's y $F8
 * (none), the enemy threads free; Ice and Elec Man's appearing blocks off
 * (7:C625 _replace_special_blockset), Fire Man's and Wily 1's fire blocks
 * back (7:C64A _fire_block_restored), Fire Man's first flame pillar. */
void mm1l_init_enemies_special_blockset(Mm1lMachine *m)
{
    int x;
    uint8_t a;
    for (x = 0x1F; x >= 0; --x) { R(A_OBJ_Y + 1u + (unsigned)x) = 0xF8u; }
    for (x = 0x0F; x >= 0; --x) { R(Z_ENEMIES_THREAD + (unsigned)x) = 0xFFu; }
    switch (R(Z_STAGE)) {
    case 1u:                                           /* Ice Man */
    case 4u:                                           /* Elec Man */
        a = R(Z_STAGE) == 1u ? 0x66u : 0x2Au;
        do {
            uint8_t i;
            R(0x0E) = a;
            R(0x0C) = 0u;
            mm1l_bankswitch_stage(m);
            i = R(0x0E);
            R(A_SB_TYPE + i) = R(0x0C);
            R(0x0C) = (uint8_t)(R(A_SB_X1 + i) | 0x08u);
            R(0x0D) = (uint8_t)(R(A_SB_Y1 + i) | 0x0Bu);
            mm1l_bankswitch_05(m);
            a = (uint8_t)(R(0x0E) - 6u);
        } while (!(a & 0x80u));
        return;
    case 6u:                                           /* Wily 1 */
        for (a = 0x1Eu;; a = (uint8_t)(a + 6u)) {
            R(0x0C) = a;
            mm1l_bankswitch_stage(m);
            R(A_SB_Y1 + R(0x0C)) = R(A_SB_Y2 + R(0x0C));
            mm1l_bankswitch_05(m);
            if (R(0x0C) == 0x2Au) { return; }
        }
    case 3u:                                           /* Fire Man */
        a = 0x54u;
        do {
            R(0x0C) = a;
            mm1l_bankswitch_stage(m);
            R(A_SB_Y1 + R(0x0C)) = R(A_SB_Y2 + R(0x0C));
            mm1l_bankswitch_05(m);
            a = (uint8_t)(R(0x0C) - 6u);
        } while (!(a & 0x80u));
        if (R(Z_SCREEN) >= 0x0Fu) { return; }
        R(A_OBJ_POINTER + 0x10u) = 0xFFu;
        R(A_OBJ_ID + 0x10u) = 0x32u;
        R(A_OBJ_FLAG + 0x10u) = 0x20u;
        R(A_OBJ_Y_SPEED_FRAC + 0x10u) = 0u;            /* 5:B045 _clean_objects_speed */
        R(A_OBJ_Y_SPEED + 0x10u) = 0u;
        R(A_OBJ_X_SPEED_FRAC + 0x10u) = 0u;
        R(A_OBJ_X_SPEED + 0x10u) = 0u;
        R(A_OBJ_FRAMESET + 0x10u) = 0u;
        R(A_OBJ_TIMER + 0x10u) = 0u;
        R(A_OBJ_Y + 0x10u) = 0xE0u;
        return;
    default:
        return;
    }
}

/* 7:C4E0 _checkpoint_ycoord: Mega Man beamed down (pointer $14) 16 pixels
 * a frame from y 4 to the checkpoint's y ($C51A + stage + checkpoint). */
void mm1l_checkpoint_ycoord(Mm1lMachine *m)
{
    uint8_t x = (uint8_t)(R(Z_STAGE) + R(Z_CHECKPOINT));
    R(A_OBJ_POINTER) = 0x14u;
    R(A_OBJ_FLAG) = 0x41u;
    R(Z_TILES_ADDRESS) = RD(0xC51Au + x);
    do {
        R(A_OBJ_FRAMESET) = 0u;
        R(A_OBJ_Y) = (uint8_t)(R(A_OBJ_Y) + 0x10u);
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    } while (R(A_OBJ_Y) != R(Z_TILES_ADDRESS));
    R(A_OBJ_Y_SPEED) = 0u;
    mm1l_bankswitch_05(m);
}

void mm1l_init_regular(Mm1lMachine *m)
{
    uint8_t x, a;
    int i;
    if (m->knob_ckpt != 0 && !m->knob_ckpt_done) {     /* (the capture's MM1_CKPT, once) */
        m->knob_ckpt_done = 1;
        R(Z_CHECKPOINT) = (uint8_t)(m->knob_ckpt * 12);
    }
    x = (uint8_t)(R(Z_CHECKPOINT) + R(Z_STAGE));
    R(Z_END_LEFT) = RD(0xC2EBu + x);                   /* checkpoint_0_respawn_room_table */
    a = R(Z_END_LEFT);                                 /* (pushed: the respawn room) */
    if (R(Z_CHECKPOINT) != 0u) { R(Z_END_LEFT) = RD(0x93FAu - 0x0Cu + x); }
    R(Z_SCREEN) = (uint8_t)(R(Z_END_LEFT) + 1u);
    mm1l_draw_entire_screen(m, R(Z_SCREEN));
    R(A_OBJ_SCREEN) = a;
    mm1l_draw_entire_screen(m, a);
    R(Z_UPDATE_OBJ_PAL) = RD(0x93C3u + x);             /* stages_checkpoints_enemies_index_table */
    R(Z_ENEMIES_INDEX) = (uint8_t)(R(Z_UPDATE_OBJ_PAL) + 1u);
    R(Z_SCROLL_INDEX) = RD(0x93A0u + x);               /* stages_checkpoints_scroll_direction_index_table */
    R(Z_END_RIGHT) = (uint8_t)((mm1l_scrolling_set(m, R(Z_SCROLL_INDEX)) & 0x1Fu) + R(Z_END_LEFT));
    R(Z_SCREEN) = R(A_OBJ_SCREEN);
    R(Z_SCREEN_X) = 0u;
    R(Z_WEAPON) = 0u;
    R(Z_BOSS_AI) = 0u;
    R(Z_SPECIAL_ENEMIES) = 0u;
    R(Z_ICE_X_FRAC) = 0u;
    R(Z_ICE_X) = 0u;
    R(A_BOSS_HP) = 0u;
    for (i = 0x0F; i >= 0; --i) {
        R(Z_ENEMIES_THREAD + (unsigned)i) = 0u;
        R(A_MAGNET_LEN + (unsigned)i) = 0u;
        R(A_MAGNET_TIMER + (unsigned)i) = 0u;
    }
    if (R(Z_CHECKPOINT) != 0u) {
        x = (uint8_t)(R(Z_CHECKPOINT) + R(Z_STAGE));
        R(Z_END_RIGHT) = RD(0x9412u - 0x0Cu + x);
    }
    mm1l_init_sprites(m, 0u, 0x40u);
    R(Z_SPRITES_PTR) = 0x20u;
    mm1l_init_enemies_special_blockset(m);
    m->wide_spawn = m->wide_spawn_req;                 /* (host: wide spawn taken here: slots 1-$1F just emptied) */
    mm1l_track_queue(m, RD(0x9394u + R(Z_STAGE)));   /* stages_track_queue_table */
    R(A_OBJ_X) = 0x80u;
    R(Z_OBJ_X) = 0x80u;
    R(A_OBJ_Y) = 0x04u;
    R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) | 0x80u);
    WR(0x2000, R(Z_PPU_CTRL));
    R(Z_NMI_WAIT) = R(Z_PPU_CTRL);
    if (R(Z_STAGE) == 0x0Bu) {
        mm1l_bankswitch(m, 6u);                        /* 7:C426 _jump_to_ending */
        mm1l_ending(m);                                /* 6:BFF0 _ending_jmp (mm1l_ending.c; never returns) */
        return;
    }
    R(Z_HP) = 0x1Cu;
    for (i = 0x13; i >= 0; --i) { R(A_OAM + 4u + (unsigned)i) = RD(0x93E6u + (unsigned)i); }   /* READY */
    mm1l_timer(m, 0xC0u);
    R(Z_MM_INVINC) = 0u;
    R(A_OBJ_TIMER) = 0u;
    mm1l_init_sprites(m, 0u, 0x40u);
    mm1l_checkpoint_ycoord(m);
    R(Z_OBJ_SCROLL_FLAG) = 1u;
    R(A_OBJ_POINTER) = 0u;
}
