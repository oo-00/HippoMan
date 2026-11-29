/* mm1l_menu.c -- MM1's weapon menu, lifted (docs/MM1_LIFT_PLAN.md, L3):
 * Start in a stage (7:C3BF _open_menu_store) -- bank 6's 6:B0CB _menu:
 * the panel drawn over the right half of the screen a column a frame,
 * the energy bars and the lives in sprites, Up/Down through the weapons
 * got, Start: the weapon's tiles and palette, the panel taken down, then
 * 7:C3E3 _close_menu.  Transcribed from the ROM with the lsmmega
 * disassembly's names, cited by bank:address. */
#include "core/mm1l_engine.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))

#define Z_SCREEN_UPDATE     0x1Cu   /* zscreen_update_flag */
#define Z_SUPER_ARM_INDEX   0x52u
#define Z_MENU_X            0x57u   /* zmenu_screen_xcoord */
#define Z_MENU_SCREEN       0x58u
#define Z_FORCE_SCREEN_FLAG 0xB4u   /* zforce_screen_flag */
#define A_OAM_Y             0x0204u /* aoam_y (sprite 0 kept) */
#define A_OAM_TILE          0x0205u
#define A_OAM_ATTR          0x0206u
#define A_OAM_X             0x0207u

/* Wily 1's rooms and the Wily Machine's: the screen shifted while the
 * menu is up (7:C3C6; open: $1B up, close: $1A down -- the ROM's). */
static int menu_shift(Mm1lMachine *m)
{
    if (R(Z_CURRENT_BOSS) != 0x0Au) {
        if (R(Z_STAGE) == 9u) {
            if (R(Z_CURRENT_BOSS) != 9u) { return 0; }
        } else if (R(Z_STAGE) != 6u) {
            return 0;
        }
    }
    return R(Z_BOSS_AI) != 0u;
}

/* 7:C400 _object_tiles_prewrite: 16 bytes of CHR from ($06)+Y in bank A
 * for the NMI's object tiles upload. */
static void object_tiles_prewrite(Mm1lMachine *m, uint8_t a, uint8_t y)
{
    uint16_t p = (uint16_t)(R(0x06) | R(0x07) << 8);
    int i;
    mm1l_bankswitch(m, a);
    for (i = 0; i < 0x10; ++i) {
        R(A_OBJ_PPU_DATA + (unsigned)i) = RD((uint16_t)(p + y));
        ++y;
    }
    mm1l_bankswitch(m, 6u);
}

/* 6:B3BF (@get_weapon_palette): weapon A's two colours (7:D485). */
static void get_weapon_palette(Mm1lMachine *m, uint8_t a)
{
    uint8_t x = (uint8_t)(a << 1);
    R(A_OBJ_PAL + 1u) = RD(0xD485u + x);
    R(A_OBJ_PAL + 2u) = RD(0xD486u + x);
    mm1l_update_object_palette(m);
}

/* 6:B3A7 (@flash): the chosen weapon's letter, shown or hidden. */
static void flash(Mm1lMachine *m, int show)
{
    uint8_t x = R(Z_WEAPON), y = (uint8_t)(((uint8_t)(x - 1u) & 7u) << 2);
    R(A_OAM_Y + y) = show ? RD(0xB527u + x) : 0xF8u;
}

/* 6:B3D1 (@draw_menu): two columns of the panel's tiles ($5B's rows),
 * the blank tile's CHR, this column's two letters. */
static void draw_menu(Mm1lMachine *m)
{
    uint8_t x = 0u, y;
    do {
        y = (uint8_t)(RD(0xB4C6u + R(Z_TILES_20SIZE)) << 3);
        do {
            R(A_SCREEN_PPU_DATA + x) = RD(0xB44Eu + y);
            ++y;
            ++x;
        } while (x & 7u);
        ++R(Z_TILES_20SIZE);
    } while (R(Z_TILES_20SIZE) & 1u);
    R(0x06) = 0u;
    R(0x07) = 0xACu;
    object_tiles_prewrite(m, 2u, R(A_OBJ_PPU_ADDR + 1u));
    R(Z_OBJ_TILES_SIZE) = 0x10u;
    R(0x0C) = 1u;
    R(0x0D) = (uint8_t)(R(Z_TIMER) << 1);
    do {
        x = R(0x0D);
        if ((uint8_t)(R(Z_GOT_WEAPON) | 1u) & RD(0xB515u + x)) {
            y = (uint8_t)(R(0x0D) << 1);
            x = RD(0xB503u + x);
            R(A_OAM_Y + x) = RD(0xB4EFu + y);
            R(A_OAM_TILE + x) = RD(0xB4F0u + y);
            R(A_OAM_ATTR + x) = 0x20u;                 /* oam_priority_background */
            R(A_OAM_X + x) = (uint8_t)(R(Z_SCREEN_X) & 0x1Fu);
            R(A_OAM_X + x) = (uint8_t)(0x8Eu - R(A_OAM_X + x));
        }
        ++R(0x0D);
    } while (!(--R(0x0C) & 0x80u));
}

static void next_row(Mm1lMachine *m)                     /* $04/$05 a row down */
{
    unsigned c = (unsigned)R(0x04) + 0x20u;
    R(0x04) = (uint8_t)c;
    R(0x05) = (uint8_t)(R(0x05) + (c >> 8));
}

static void change_oam_attributes(Mm1lMachine *m)        /* @change_oam_attributes */
{
    int x;
    for (x = 0x1C; x >= 0; x -= 4) { R(A_OAM_ATTR + (unsigned)x) = 0u; }
    R(A_OAM_ATTR + (uint8_t)(((uint8_t)(R(Z_WEAPON) - 1u) & 7u) << 2)) = 1u;   /* oam_palette_1 */
}

/* 6:B0CB _menu */
static void menu(Mm1lMachine *m)
{
    uint8_t keep_frame, keep_stomp, keep_force, keep_running, keep_water, keep_undo, x, y, a;
    unsigned c = (unsigned)R(Z_SCREEN_X) + 0x80u;
    R(Z_MENU_X) = (uint8_t)c;
    R(Z_MENU_SCREEN) = (uint8_t)(R(Z_SCREEN) + (c >> 8));
    R(0x05) = R(Z_MENU_SCREEN);
    R(Z_MENU_X) = (uint8_t)((R(Z_MENU_X) & 0xE0u) | 4u);
    R(0x04) = R(Z_MENU_X);
    keep_frame = R(Z_NMI_FRAME);
    keep_stomp = R(Z_GUTS_STOMP);
    keep_force = R(Z_FORCE_SCREEN_FLAG);
    keep_running = R(Z_RUNNING_TYPE);
    keep_water = R(Z_WATER_DELAY);
    keep_undo = R(Z_UNDO_RUNNING);
    mm1l_init_sprites(m, 4u, 0x3Fu);
    R(A_OBJ_Y + 5u) = 0xF8u;
    get_weapon_palette(m, 0u);
    mm1l_track_queue(m, 0x22u);                        /* track_pause */
    mm1l_nmi_wait(m);
    R(A_OBJ_PPU_ADDR) = 0x0Eu;
    R(A_OBJ_PPU_ADDR + 1u) = 0u;
    R(Z_GUTS_STOMP) = 0u;
    R(Z_TILES_20SIZE) = 0u;
    R(Z_TIMER) = 0u;
    R(Z_FORCE_SCREEN_FLAG) = 0u;
    R(Z_RUNNING_TYPE) = 0u;
    R(Z_WATER_DELAY) = 0u;
    R(Z_UNDO_RUNNING) = 0u;
    R(Z_OBJECT_POINTER) = R(Z_GOT_WEAPON);
    for (;;) {                                         /* the panel: 5 columns of 3 rows */
        for (x = 0u; x != 3u; x = (uint8_t)(R(Z_TILES_ADDRESS) + 1u)) {
            R(Z_TILES_ADDRESS) = x;
            R(0x0D) = 0u;
            (void)mm1l_xycoord_to_ppu_address(m);
            x = mm1l_attributes_to_ppu_address(m, 0x12u);
            R(A_SCREEN_PPU_ADDR + x) = RD(0xB4E4u + R(Z_STAGE));
            R(Z_SCREEN_UPDATE) = 1u;
            draw_menu(m);
            mm1l_nmi_wait(m);
            R(A_OBJ_PPU_ADDR + 1u) = (uint8_t)(R(A_OBJ_PPU_ADDR + 1u) + 0x10u);
            if ((uint8_t)(R(Z_TILES_ADDRESS) + 1u) == 3u) { break; }
            next_row(m);
        }
        if (++R(Z_TIMER) == 5u) { break; }
        R(0x04) = (uint8_t)((uint8_t)(R(Z_TIMER) << 2) + R(Z_MENU_X));
        R(0x05) = R(Z_MENU_SCREEN);
    }
    R(0x0F) = 0x20u;                                   /* the energy bars */
    for (R(0x0C) = 1u; R(0x0C) != 8u; ++R(0x0C)) {
        x = R(0x0C);
        R(0x0D) = (uint8_t)(0x9Bu - (R(Z_SCREEN_X) & 0x1Fu));
        y = RD(0xB51Fu + x);
        if ((R(Z_GOT_WEAPON) & RD(0xB515u + x)) == 0u) { continue; }
        R(0x0E) = RD(0xB4EFu + (uint8_t)(x << 1));
        a = R(Z_HP + y);
        R(0x10) = (uint8_t)(a >> 2);
        R(0x11) = (uint8_t)(0xECu - (a & 3u));
        for (x = 0u; x != 7u; ++x) {
            a = x < R(0x10) ? 0xE8u : (x == R(0x10) ? R(0x11) : 0xECu);
            y = R(0x0F);
            R(A_OAM_TILE + y) = a;
            R(A_OAM_Y + y) = R(0x0E);
            R(A_OAM_ATTR + y) = 1u;
            R(A_OAM_X + y) = R(0x0D);
            R(0x0F) = (uint8_t)(y + 4u);
            R(0x0D) = (uint8_t)(R(0x0D) + 8u);
        }
    }
    R(0x0C) = (uint8_t)(0xA8u - (R(Z_SCREEN_X) & 0x1Fu));   /* the lives */
    for (x = 0x18u; x-- != 0u;) {
        R(A_OAM_Y + 0xE4u + x) = RD(0xB52Fu + x);
        if ((x & 3u) == 3u) { R(A_OAM_Y + 0xE4u + x) = (uint8_t)(R(0x0C) + R(A_OAM_Y + 0xE4u + x)); }
    }
    mm1l_div_to_constants(m, 0x0Au, R(Z_1UP), 0u);
    a = R(0x05);
    R(A_OAM_TILE + 0xF4u) = (uint8_t)(a | 0xF0u);
    R(0x05) = (uint8_t)(a << 1);
    R(0x05) = (uint8_t)((uint8_t)(a << 3) + R(0x05));
    R(A_OAM_TILE + 0xF8u) = (uint8_t)((uint8_t)(R(Z_1UP) - R(0x05)) | 0xF0u);
    R(Z_WEAPON) = RD(0xB50Du + R(Z_WEAPON));
    change_oam_attributes(m);
    for (;;) {                                         /* Up, Down, Start */
        if ((R(Z_NMI_FRAME) & 7u) == 0u) { flash(m, (R(Z_NMI_FRAME) & 8u) != 0u); }
        mm1l_nmi_wait(m);
        a = (uint8_t)(R(Z_JOY1_BITS) & 0x38u);
        if (a == 0u) { continue; }
        flash(m, 1);
        if ((a & 0x30u) == 0u) { break; }
        if (a & 0x10u) {
            do {
                R(Z_WEAPON) = (uint8_t)((R(Z_WEAPON) - 1u) & 7u);
            } while (R(Z_WEAPON) != 0u && (R(Z_GOT_WEAPON) & RD(0xB515u + R(Z_WEAPON))) == 0u);
        } else {
            do {
                R(Z_WEAPON) = (uint8_t)((R(Z_WEAPON) + 1u) & 7u);
            } while (R(Z_WEAPON) != 0u && (R(Z_GOT_WEAPON) & RD(0xB515u + R(Z_WEAPON))) == 0u);
        }
        mm1l_track_queue(m, 0x1Fu);                    /* track_select */
        change_oam_attributes(m);
    }
    R(Z_WEAPON) = RD(0xB51Fu + R(Z_WEAPON));           /* @start_pressed */
    mm1l_init_sprites(m, 4u, 0x3Fu);
    R(Z_OBJ_RAM_INDEX) = 0u;
    x = R(Z_WEAPON);
    if (x == 6u) {
        a = RD(0xB2E1u + R(Z_STAGE));
        y = RD(0xB2ECu + R(Z_STAGE));
    } else {
        y = 2u;
        a = RD(0xB39Fu + x);
    }
    R(Z_OBJECT_POINTER) = a;
    R(Z_TILES_20SIZE) = y;
    R(0x04) = R(Z_MENU_X);
    R(0x05) = R(Z_MENU_SCREEN);
    R(A_OBJ_PPU_ADDR) = 0x0Eu;
    R(A_OBJ_PPU_ADDR + 1u) = 0u;
    R(Z_TIMER) = 0u;
    do {                                               /* the stage redrawn, the weapon's tiles */
        for (x = 0u; x != 3u; x = (uint8_t)(R(Z_TILES_ADDRESS) + 1u)) {
            R(Z_TILES_ADDRESS) = x;
            R(0x0D) = 0u;
            R(Z_SCREEN_UPDATE) = 0u;
            mm1l_update_stage_screen(m);               /* 7:C41B _update_menu_screen */
            mm1l_bankswitch(m, 6u);
            R(0x07) = R(Z_OBJECT_POINTER);
            R(0x06) = 0u;
            object_tiles_prewrite(m, R(Z_TILES_20SIZE), R(A_OBJ_PPU_ADDR + 1u));
            R(Z_OBJ_TILES_SIZE) = 0x10u;
            mm1l_nmi_wait(m);
            R(A_OBJ_PPU_ADDR + 1u) = (uint8_t)(R(A_OBJ_PPU_ADDR + 1u) + 0x10u);
            next_row(m);
        }
        ++R(Z_TIMER);
        R(0x04) = (uint8_t)((uint8_t)(R(Z_TIMER) << 2) + R(Z_MENU_X));
        R(0x05) = R(Z_MENU_SCREEN);
    } while (R(Z_TIMER) != 5u);
    R(0x07) = R(Z_OBJECT_POINTER);
    R(0x06) = 0u;
    object_tiles_prewrite(m, R(Z_TILES_20SIZE), R(A_OBJ_PPU_ADDR + 1u));
    R(Z_OBJ_TILES_SIZE) = 0x10u;
    get_weapon_palette(m, R(Z_WEAPON));
    mm1l_nmi_wait(m);
    R(Z_SUPER_ARM_INDEX) = 0xFFu;
    R(Z_UNDO_RUNNING) = keep_undo;
    R(Z_WATER_DELAY) = keep_water;
    R(Z_RUNNING_TYPE) = keep_running;
    R(Z_FORCE_SCREEN_FLAG) = keep_force;
    R(Z_GUTS_STOMP) = keep_stomp;
    R(Z_NMI_FRAME) = keep_frame;
}

/* 7:C3BF _open_menu_store ... 7:C3E3 _close_menu */
void mm1l_open_menu_store(Mm1lMachine *m)
{
    mm1l_bankswitch(m, 6u);
    if (menu_shift(m)) { ++R(Z_SCREEN); }
    menu(m);                                           /* 6:BFF3 _open_menu_jmp */
    if (menu_shift(m)) { --R(Z_SCREEN_X); }
    mm1l_bankswitch_05(m);
}
