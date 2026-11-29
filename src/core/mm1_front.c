/* mm1_front.c -- MM1's own title, game-over screen and stage select (M9);
 * see mm1_front.h.  Transcribed from mm1_lsmmega (home/nmi.asm,
 * home/nmi_wait.asm, home/palette.asm, home/screen.asm, home/tiles_init.asm,
 * home/init_stage_palette_special_blockset.asm, home/title_game_over_screen.asm,
 * engine/game_over.asm, home/init_stage_select.asm, engine/stage_select.asm);
 * the labels in the comments are that disassembly's.  Every table address is
 * one in the player's mm1.nes, read at run time. */
#include "mm1_front.h"

#include <string.h>

/* ── MM1's RAM (ram/ram.asm) ───────────────────────────────────────────── */
#define Z04                 0x04u
#define Z05                 0x05u
#define Z0C                 0x0Cu
#define Z0D                 0x0Du
#define Z0E                 0x0Eu
#define Z0F                 0x0Fu
#define Z10                 0x10u
#define Z11                 0x11u
#define Z12                 0x12u
#define ZJOY1_PRESSED       0x14u
#define ZJOY2_PRESSED       0x15u
#define ZJOY1_PRESSED_FRAME 0x16u
#define ZJOY2_PRESSED_FRAME 0x17u
#define ZJOY1_PRESSED_BITS  0x18u
#define ZJOY2_PRESSED_BITS  0x19u
#define ZSCREEN_XCOORD      0x1Au
#define ZSCREEN             0x1Bu
#define ZSCREEN_UPDATE_FLAG 0x1Cu
#define ZSCREEN_YCOORD      0x1Eu
#define ZNMI_WAIT           0x1Fu
#define ZNMI_FRAME          0x23u
#define ZPAL_TYPE           0x34u
#define ZPAL_ADDRESS        0x35u
#define ZPAL_FLAG           0x37u
#define ZPAL_ALTERNATIVE    0x38u
#define ZPAL_ORIGINAL       0x3Au
#define ZTIMER              0x3Cu
#define ZCLEAR_POINTS       0x3Du
#define ZBOSS_AI_POINTER    0x3Eu
#define ZCURRENT_BANKSWITCH 0x42u
#define ZTRACK_QUEUE_PTR    0x45u
#define ZTILES_ADDRESS      0x59u
#define ZOBJECT_POINTER     0x5Au
#define ZTILES_UPDATE_20    0x5Bu
#define ZOBJ_TILES_SIZE     0x5Eu
#define ZMEGAMAN_HP         0x6Au        /* and the 7 weapons' energy after it */
#define ZWATER_DELAY        0x95u
#define ZCURRENT_BOSS       0xACu
#define ZPPU_MASK           0xFEu
#define ZPPU_CTRL           0xFFu
#define AOAM                0x200u
#define AOAM_Y              0x204u       /* aoam_y..aoam_x: OAM from sprite 1 */
#define AOAM_TILES          0x205u
#define AOAM_ATTRIBUTES     0x206u
#define AOAM_X              0x207u
#define ASCREEN_ATTR_ADDR   0x312u
#define ASCREEN_ATTR_DATA   0x314u
#define AOBJECT_PPU_ADDRESS 0x380u
#define AOBJECT_PPU_DATA    0x382u
#define ABG_PAL_ORIGINAL    0x3D0u
#define ABG_PAL_ALTERNATIVE 0x3F0u
#define AOBJECT_POINTER     0x400u
#define AOBJECT_FLAG        0x420u
#define AOBJECT_FRAMESET_T  0x440u
#define AOBJECT_XCOORD      0x480u
#define AOBJECT_XCOORD_FRAC 0x4A0u
#define ATRACK_QUEUE        0x580u
#define AOBJECT_YCOORD      0x600u
#define AOBJECT_YCOORD_FRAC 0x620u
#define AOBJECT_TIMER       0x640u
#define AOBJECT_YSPEED_FRAC 0x660u
#define AOBJECT_YSPEED      0x680u
#define AOBJECT_FROZEN_T    0x6A0u

/* ── MM1's tables (mm1.nes; bank, address) ─────────────────────────────── */
#define B7_INIT_SS_TILES        0xD81Eu  /* 10 x (bank, pages) */
#define B7_INIT_SS_TILES_ADDR   0xD832u  /* 10 words */
#define BS_TILES_INIT_REGULAR   0x8D00u  /* the stage's bank: count, (a, pages) */
#define BS_TILES_INIT_WILY      0x8D20u
#define BS_PALETTE_REGULAR      0x8CA0u
#define BS_PALETTE_WILY         0x8CD0u
#define B4_GAME_OVER_SCREEN     0x8EA1u  /* bank 4 = stage 10's */
#define B4_TITLE_ATTRIBUTES     0x8EC7u
#define B4_TITLE_HI             0x8ECFu
#define B4_TITLE_LO             0x8ED6u
#define B4_TITLE_LENGTH         0x8EDDu
#define B4_TITLE_SPECIAL        0x8EE4u
#define B6_SS_REGULAR_PALETTES  0xBDABu
#define B6_BS_FLASH_ALTERNATIVE 0xBDCBu
#define B6_SS_GUTSMAN_PALETTES  0xBDDBu
#define B6_BS_FLASH_ORIGINAL    0xBE0Bu
#define B6_FRAME_REGULAR        0xBE1Bu
#define B6_FRAME_GUTSMAN        0xBE3Fu
#define B6_FRAME_DR_WILY        0xBE63u
#define B6_FRAME_COORD          0xBE87u
#define B6_SS_LO_ATTRIBUTES     0xBE95u
#define B6_SS_ATTRIBUTES        0xBE9Cu
#define B6_SS_DR_WILY_LO_ATTR   0xBEA6u
#define B6_SS_LO_ADD_ATTRIBUTES 0xBEAAu
#define B6_SS_LEFT_RIGHT        0xBEB0u
#define B6_SS_OBJECTS           0xBECAu  /* 7 x (id, y, x, flag) */
#define B6_BS_SPEED             0xBEE6u  /* 7 x (ys, ysf, xs, xsf) */
#define B6_BS_ID                0xBF02u
#define B6_BS_LANDING_ID        0xBF09u
#define B6_BS_TILES_ADD         0xBF10u
#define B6_BS_OAM_PALETTE       0xBF17u
#define B6_SS_ANIMATION         0xBF1Eu
#define B6_SS_STRING            0xBF5Bu
#define B6_SS_STRING_TABLE      0xBF6Fu
#define B6_SS_SELECT_STAGE      0xBFACu
#define B6_SS_CLEAR_FLAGS       0xBFCCu
#define B6_BS_DR_WILY_PALETTES  0xBDEBu
#define B6_OAM_FRAMESET_POINTERS 0x8186u
#define B6_OAM_SPRITES_POINTERS 0x8000u
#define B6_OAMCOORD_POINTERS    0x82AAu
#define B6_OAM_YCOORD           0x833Au
#define B6_OAM_XLEFTCOORD       0x843Au
#define B6_OAM_XRIGHTCOORD      0x853Au

#define STAGE_GUTSMAN  5u
#define STAGE_WILY1    6u
#define STAGE_BOMBMAN  2u
#define OBJECTS_RIGHT  0x40u
#define START_BUTTON   0x08u
#define SELECT_BUTTON  0x04u
#define LEFT_BUTTON    0x40u
#define RIGHT_BUTTON   0x80u

#define T_STAGE_SELECT 0x01u
#define T_BOSS_SHOW    0x02u
#define T_GAME_OVER    0x03u
#define T_PRESS_START  0x1Cu
#define T_SELECT       0x1Fu
#define T_POINTS       0x21u
#define T_WILY_UFO     0x11u
#define T_MUTE_SFX     0xFEu
#define T_MUTE_MUSIC   0xFFu

#define R(a) (fr->ram[(a) & 0x7FFu])

/* A byte of bank b at CPU address a ($8000-$BFFF, or $C000+ in the fixed
 * bank 7). */
static uint8_t rom(const Mm1FrontIO *io, uint8_t b, uint16_t a)
{
    if (a >= 0xC000u) { return io->prg[7u * 0x4000u + (a - 0xC000u)]; }
    return io->prg[(unsigned)(b & 7u) * 0x4000u + (a & 0x3FFFu)];
}

/* A CPU read: RAM, the switched bank, or the fixed bank. */
static uint8_t mem(const Mm1Front *fr, const Mm1FrontIO *io, uint16_t a)
{
    if (a < 0x2000u) { return fr->ram[a & 0x7FFu]; }
    return rom(io, fr->bank, a);
}

static uint16_t word(const Mm1Front *fr, uint8_t zp)
{
    return (uint16_t)(fr->ram[zp] | (fr->ram[(uint8_t)(zp + 1u)] << 8));
}

static void ppu_at(const Mm1FrontIO *io, uint8_t hi, uint8_t lo)
{
    io->ppu_addr(io->user, hi);
    io->ppu_addr(io->user, lo);
}

static uint8_t ppu_read(Mm1Front *fr, const Mm1FrontIO *io)   /* $2007 */
{
    uint8_t v = fr->read_buf;
    fr->read_buf = io->ppu_read(io->user);
    return v;
}

/* _track_queue */
static void track_queue(Mm1Front *fr, uint8_t id)
{
    uint8_t x = R(ZTRACK_QUEUE_PTR);
    if (x == 0x10u) { return; }
    R(ATRACK_QUEUE + x) = id;
    R(ZTRACK_QUEUE_PTR) = (uint8_t)(x + 1u);
}

/* _init_sprites: x sprites hidden from OAM offset y. */
static void init_sprites(Mm1Front *fr, uint8_t y, uint8_t x)
{
    do { R(AOAM + y) = 0xF8u; y = (uint8_t)(y + 4u); } while (--x != 0u);
}

/* _palette_update_do: (type & $F0) bytes from zpalette_update_address to
 * $3F00 (or $3F10: type bit 3). */
static void palette_update_do(Mm1Front *fr, const Mm1FrontIO *io, uint8_t type)
{
    uint16_t src = word(fr, ZPAL_ADDRESS);
    unsigned n = type & 0xF0u, y;
    ppu_at(io, 0x3Fu, (uint8_t)((type << 1) & 0x10u));
    for (y = 0u; y < n; ++y) { io->ppu_write(io->user, mem(fr, io, (uint16_t)(src + y))); }
    ppu_at(io, 0x3Fu, 0x00u);
    ppu_at(io, 0x00u, 0x00u);
    R(ZPAL_TYPE) = 0u;
}

/* _palette_update: every 8 frames the original or alternative palette (a
 * flash) while zpalette_update_flag counts down; the original at its end. */
static void palette_update(Mm1Front *fr, const Mm1FrontIO *io)
{
    if ((R(ZPAL_FLAG) & 7u) == 0u) {
        uint8_t zp = (R(ZPAL_FLAG) & 8u) ? ZPAL_ALTERNATIVE : ZPAL_ORIGINAL;
        uint8_t type = R(ZPAL_TYPE);
        R(ZPAL_ADDRESS) = R(zp);  R(ZPAL_ADDRESS + 1u) = R(zp + 1u);
        palette_update_do(fr, io, type);
        R(ZPAL_TYPE) = type;
    }
    if (--R(ZPAL_FLAG) == 0u) {
        R(ZPAL_ADDRESS) = R(ZPAL_ORIGINAL);  R(ZPAL_ADDRESS + 1u) = R(ZPAL_ORIGINAL + 1u);
        palette_update_do(fr, io, R(ZPAL_TYPE));
        if (R(ZBOSS_AI_POINTER) != 0u && R(ZBOSS_AI_POINTER) < 5u) { R(ZBOSS_AI_POINTER)++; }
    }
}

/* _update_background_palette(_alternative) */
static void update_background_palette(Mm1Front *fr, int alternative)
{
    R(ZPAL_ORIGINAL) = R(ZPAL_ALTERNATIVE) = (uint8_t)ABG_PAL_ORIGINAL;
    R(ZPAL_ORIGINAL + 1u) = R(ZPAL_ALTERNATIVE + 1u) = (uint8_t)(ABG_PAL_ORIGINAL >> 8);
    R(ZPAL_TYPE) = 0x10u;
    R(ZPAL_FLAG) = 0x01u;
    if (alternative) {
        R(ZPAL_ALTERNATIVE) = (uint8_t)ABG_PAL_ALTERNATIVE;
        R(ZPAL_ALTERNATIVE + 1u) = (uint8_t)(ABG_PAL_ALTERNATIVE >> 8);
    }
}

/* _screen_update @attribute_update: one attribute (or, the stage select's
 * letters, tile) byte read back, masked (data) and or'ed (data + 1). */
static void attribute_update(Mm1Front *fr, const Mm1FrontIO *io, unsigned y)
{
    uint8_t hi = R(ASCREEN_ATTR_ADDR + y), lo = R(ASCREEN_ATTR_ADDR + 1u + y), v;
    ppu_at(io, hi, lo);
    (void)ppu_read(fr, io);
    v = (uint8_t)((ppu_read(fr, io) & R(ASCREEN_ATTR_DATA + y)) | R(ASCREEN_ATTR_DATA + 1u + y));
    ppu_at(io, hi, lo);
    io->ppu_write(io->user, v);
}

/* _screen_update @draw_horizontal: n queued 32x32 blocks (21 bytes each:
 * PPU address, 16 tiles in 4-tile columns written down the page, the
 * attribute's address and byte). */
static void screen_update_columns(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned base = 0u;
    if (io->ppu_inc32 != NULL) { io->ppu_inc32(io->user, 1); }
    for (;;) {
        unsigned y = 0u;
        uint8_t mask = 3u;
        if ((((R(0x301u + base) & 0x80u) | R(0x300u + base)) & 0x83u) == 0x83u) { mask = 1u; }
        for (;;) {
            ppu_at(io, R(0x300u + base), R(0x301u + base));
            do { io->ppu_write(io->user, R(0x302u + base + y)); ++y; } while ((y & mask) != 0u);
            if (mask != 3u) { y += 2u; }
            if ((y & 0x0Fu) == 0u) { break; }
            R(0x301u + base)++;
        }
        ppu_at(io, R(ASCREEN_ATTR_ADDR + base), R(ASCREEN_ATTR_ADDR + 1u + base));
        io->ppu_write(io->user, R(ASCREEN_ATTR_DATA + base));
        if (--R(ZSCREEN_UPDATE_FLAG) == 0u) { break; }
        base += 0x15u;
    }
    if (io->ppu_inc32 != NULL) { io->ppu_inc32(io->user, 0); }
}

/* _screen_update: the column path, or ($8n) n attribute updates.  The
 * vertical path ($40) never runs here. */
static void screen_update(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint8_t f = R(ZSCREEN_UPDATE_FLAG);
    unsigned x, y = 0u;
    if (f != 0u && (f & 0xC0u) == 0u) { screen_update_columns(fr, io); return; }
    if (f == 0u || f == 0x40u) { return; }
    for (x = f & 0x0Fu; x != 0u; --x) { attribute_update(fr, io, y); y += 4u; }
    R(ZSCREEN_UPDATE_FLAG) = 0u;
}

/* _init_object_tiles (the NMI's object tile upload) */
static void object_tiles_update(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned x = 0u;
    ppu_at(io, R(AOBJECT_PPU_ADDRESS), R(AOBJECT_PPU_ADDRESS + 1u));
    do { io->ppu_write(io->user, R(AOBJECT_PPU_DATA + x)); ++x; } while (--R(ZOBJ_TILES_SIZE) != 0u);
}

/* MM1's NMI (home/nmi.asm) and the frame it shows. */
static uint8_t nmi_and_frame(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint8_t ctrl = R(ZPPU_CTRL), sx = R(ZSCREEN_XCOORD), sy = R(ZSCREEN_YCOORD), pad;
    if (R(ZNMI_WAIT) == 0u) {
        R(ZPPU_CTRL) &= 0x7Fu;                               /* _nmi_disable */
        R(ZPPU_MASK) &= (uint8_t)~0x18u;
        screen_update(fr, io);
        if (R(ZPAL_FLAG) != 0u) { palette_update(fr, io); }
        if (R(ZOBJ_TILES_SIZE) != 0u) { object_tiles_update(fr, io); }
        ctrl = (uint8_t)((R(ZPPU_CTRL) & 0xFCu) | (R(ZSCREEN) & 1u));
        sx = R(ZSCREEN_XCOORD);
        sy = R(ZSCREEN_YCOORD);                              /* no shake: +0, +0 */
        R(ZPPU_MASK) |= 0x1Eu;
        R(ZPPU_CTRL) = (uint8_t)(ctrl | 0x80u);
        ctrl = R(ZPPU_CTRL);
        R(ZNMI_WAIT) = 1u;
        R(ZNMI_FRAME)++;
    }
    {   /* the sound queue, newest first: music and sfx up to $32, the fades
         * and mutes ($FD-$FF) */
        uint8_t x = R(ZTRACK_QUEUE_PTR);
        while (x != 0u) {
            uint8_t id = R(ATRACK_QUEUE + x - 1u);
            if (id >= 0xFDu || id < 0x33u) { io->sound(io->user, id); }
            --x;
        }
        R(ZTRACK_QUEUE_PTR) = 0u;
    }
    pad = io->frame(io->user, &fr->ram[AOAM], ctrl, R(ZPPU_MASK), sx, sy);
    return pad;
}

/* _nmi_wait: the frame, then the pad (_joy) and its new presses. */
static void nmi_wait(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint8_t pad;
    if (R(ZWATER_DELAY) == 0u) {
        R(ZJOY1_PRESSED_FRAME) = R(ZJOY1_PRESSED);
        R(ZJOY2_PRESSED_FRAME) = R(ZJOY2_PRESSED);
    }
    R(ZNMI_WAIT) = 0u;
    pad = nmi_and_frame(fr, io);
    if (R(ZWATER_DELAY) != 0u) { return; }
    R(ZJOY1_PRESSED) = pad;
    R(ZJOY2_PRESSED) = 0u;
    R(ZJOY1_PRESSED_BITS) = (uint8_t)((pad ^ R(ZJOY1_PRESSED_FRAME)) & pad);
    R(ZJOY2_PRESSED_BITS) = 0u;
}

/* _nmi_disable */
static void nmi_disable(Mm1Front *fr)
{
    R(ZPPU_CTRL) &= 0x7Fu;
    R(ZPPU_MASK) &= (uint8_t)~0x18u;
}

/* _bankswitch_stage */
static void bankswitch_stage(Mm1Front *fr)
{
    uint8_t s = R(M1R_CURRENT_STAGE);
    fr->bank = (uint8_t)(s >= 6u ? s - 6u : s);
    R(ZCURRENT_BANKSWITCH) = fr->bank;
}

static void bankswitch(Mm1Front *fr, uint8_t b)
{
    fr->bank = b;
    R(ZCURRENT_BANKSWITCH) = b;
}

/* _tiles_init: the stage's CHR, whole pages, from its tiles_init list. */
static void tiles_init(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint16_t list = (R(M1R_CURRENT_STAGE) >= STAGE_WILY1) ? BS_TILES_INIT_WILY : BS_TILES_INIT_REGULAR;
    uint8_t n, i;
    bankswitch_stage(fr);
    n = mem(fr, io, list);
    ppu_at(io, 0x00u, 0x00u);
    for (i = 0u; i < n; ++i) {
        uint8_t a, pages, b;
        uint16_t src;
        bankswitch_stage(fr);
        a = mem(fr, io, (uint16_t)(list + 1u + 2u * i));
        pages = mem(fr, io, (uint16_t)(list + 2u + 2u * i));
        src = (uint16_t)((((a & 0xFCu) >> 2) | 0x80u) << 8);       /* _tiles_address */
        b = (uint8_t)(a & 3u);
        bankswitch(fr, b);
        do {
            unsigned y;
            for (y = 0u; y < 256u; ++y) { io->ppu_write(io->user, mem(fr, io, (uint16_t)(src + y))); }
            src = (uint16_t)(src + 0x100u);
        } while (--pages != 0u);
    }
    bankswitch(fr, 5u);
}

/* _init_stage_palette_special_blockset, its palette half: 32 bytes to the
 * PPU, 48 (original and alternative) to abackground_palette_original. */
static void init_stage_palette(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint16_t src = (R(M1R_CURRENT_STAGE) >= STAGE_WILY1) ? BS_PALETTE_WILY : BS_PALETTE_REGULAR;
    int y;
    bankswitch_stage(fr);
    R(ZPAL_ADDRESS) = (uint8_t)src;  R(ZPAL_ADDRESS + 1u) = (uint8_t)(src >> 8);
    palette_update_do(fr, io, 0x20u);
    for (y = 0x2F; y >= 0; --y) { R(ABG_PAL_ORIGINAL + (unsigned)y) = mem(fr, io, (uint16_t)(src + (unsigned)y)); }
    {   /* the special blocks: count, then count x 6 bytes, to $0720 */
        uint16_t sb = (R(M1R_CURRENT_STAGE) >= STAGE_WILY1) ? 0x8EA0u : 0x8E00u;
        unsigned n = mem(fr, io, sb), k;
        R(0x720u) = (uint8_t)(n * 2u);
        for (k = (n * 6u + 1u) & 0xFFu; k >= 1u; --k) { R(0x720u + k - 1u) = mem(fr, io, (uint16_t)(sb + k - 1u)); }
    }
    bankswitch(fr, 5u);
}

/* _title_game_over_screen */
static void title_game_over_screen(Mm1Front *fr, const Mm1FrontIO *io)
{
    int game_over = (R(M1R_1UP) & 0x80u) != 0u;
    uint8_t fill = game_over ? 0xA0u : 0x7Fu, y = 0u;
    unsigned i, j;
    int x;
    bankswitch_stage(fr);
    ppu_at(io, 0x20u, 0x00u);
    for (i = 0u; i < 15u * 64u; ++i) { io->ppu_write(io->user, fill); }
    if (!game_over) {
        for (x = 7; x >= 0; --x) {
            for (j = 0u; j < 8u; ++j) { io->ppu_write(io->user, mem(fr, io, (uint16_t)(B4_TITLE_ATTRIBUTES + (unsigned)x))); }
        }
        for (x = 6; x >= 0; --x) {                           /* the logo */
            uint8_t n = mem(fr, io, (uint16_t)(B4_TITLE_LENGTH + (unsigned)x));
            ppu_at(io, mem(fr, io, (uint16_t)(B4_TITLE_HI + (unsigned)x)),
                   mem(fr, io, (uint16_t)(B4_TITLE_LO + (unsigned)x)));
            while (n-- != 0u) { io->ppu_write(io->user, y); ++y; }
        }
        ppu_at(io, 0x23u, 0xDEu);
        io->ppu_write(io->user, 0xA0u);
        ppu_at(io, 0x21u, 0xD9u);
        io->ppu_write(io->user, 0x94u);                      /* 'T' */
        io->ppu_write(io->user, 0x8Du);                      /* 'M' */
        {
            uint16_t p = B4_TITLE_SPECIAL;
            for (i = 0u; i < 4u; ++i) {
                uint8_t hi = mem(fr, io, p), lo = mem(fr, io, (uint16_t)(p + 1u)), n = mem(fr, io, (uint16_t)(p + 2u));
                p = (uint16_t)(p + 3u);
                ppu_at(io, hi, lo);
                while (n-- != 0u) { io->ppu_write(io->user, mem(fr, io, p)); ++p; }
            }
        }
    } else {                                     /* @draw_game_over_screen_attributes */
        uint16_t p = B4_GAME_OVER_SCREEN;
        for (i = 0u; i < 64u; ++i) { io->ppu_write(io->user, 0xAAu); }
        R(ABG_PAL_ORIGINAL + 11u) = 0x11u;       /* light_azure */
        update_background_palette(fr, 0);
        palette_update(fr, io);
        while (p != (uint16_t)(B4_GAME_OVER_SCREEN + 0x26u)) {
            uint8_t hi = mem(fr, io, p), lo = mem(fr, io, (uint16_t)(p + 1u)), n = mem(fr, io, (uint16_t)(p + 2u));
            p = (uint16_t)(p + 3u);
            ppu_at(io, hi, lo);
            while (n-- != 0u) { io->ppu_write(io->user, mem(fr, io, p)); ++p; }
        }
        ppu_at(io, 0x21u, 0x6Du);
        for (x = 6; x >= 0; --x) { io->ppu_write(io->user, (uint8_t)(R(M1R_SCORE + (unsigned)x) | 0xD0u)); }
        R(ZSCREEN_XCOORD) = 0u;
        R(ZSCREEN) = 0u;
        track_queue(fr, T_GAME_OVER);
    }
    /* @done */
    R(M1R_STAGE_SELECT) = 0u;
    init_sprites(fr, 0u, 0x40u);
    R(ZPPU_CTRL) |= 0x80u;
    if (game_over) {                             /* @draw_game_over_screen_object */
        uint8_t sel = 1u;
        R(AOAM_Y) = 0x80u;  R(AOAM_TILES) = 0xDAu;  R(AOAM_ATTRIBUTES) = 0x01u;  R(AOAM_X) = 0x50u;
        for (;;) {
            R(M1R_STAGE_SELECT) = sel;
            do { nmi_wait(fr, io); } while ((R(ZJOY1_PRESSED_BITS) & (SELECT_BUTTON | START_BUTTON)) == 0u);
            if (R(ZJOY1_PRESSED_BITS) & START_BUTTON) { break; }
            sel = (uint8_t)(R(M1R_STAGE_SELECT) ^ 1u);
            R(AOAM_Y) = sel ? 0x80u : 0x90u;     /* CONTINUE / STAGE SELECT */
        }
    } else {
        do { nmi_wait(fr, io); } while (R(ZJOY1_PRESSED) != START_BUTTON);
        update_background_palette(fr, 1);
        R(ZPAL_FLAG) = 0x78u;
        R(ZTIMER) = 0x80u;
        do { nmi_wait(fr, io); } while (--R(ZTIMER) != 0u);
    }
    nmi_disable(fr);                             /* @return */
    bankswitch(fr, 5u);
}

void mm1_front_init(Mm1Front *fr)
{
    if (fr == NULL) { return; }
    memset(fr, 0, sizeof *fr);
    R(ZPPU_CTRL) = 0x10u;                        /* background_table_right */
    R(ZPPU_MASK) = 0x06u;                        /* the leftmost columns shown */
    fr->bank = 5u;
}

int mm1_front_title(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned x;
    if (fr == NULL || io == NULL) { return 0; }
    /* _game_over */
    R(ZCURRENT_BOSS) = R(M1R_CURRENT_STAGE);
    R(M1R_CURRENT_STAGE) = 0x0Au;
    tiles_init(fr, io);
    init_stage_palette(fr, io);
    title_game_over_screen(fr, io);
    for (x = 0u; x < 8u; ++x) { R(M1R_SCORE + x) = 0u; }
    R(M1R_1UP) = 0x02u;
    R(M1R_CURRENT_STAGE) = R(ZCURRENT_BOSS);
    return R(M1R_STAGE_SELECT);
}

/* ── The stage select (engine/stage_select.asm) ───────────────────────── */

/* @boss_show_animation_regular_common: the frameset z0D at (z0F, z0E), flag
 * z10, into OAM from x; returns the next OAM offset. */
static uint8_t boss_show_regular_common(Mm1Front *fr, const Mm1FrontIO *io, uint8_t x)
{
    uint16_t set, coords;
    uint8_t n, k = 0u, c = 2u, stage = R(M1R_CURRENT_STAGE);
    set = (uint16_t)(rom(io, 6u, (uint16_t)(B6_OAM_SPRITES_POINTERS + R(Z0D) * 2u)) |
                     (rom(io, 6u, (uint16_t)(B6_OAM_SPRITES_POINTERS + R(Z0D) * 2u + 1u)) << 8));
    n = rom(io, 6u, set);
    {
        uint8_t id2 = (uint8_t)(rom(io, 6u, (uint16_t)(set + 1u)) * 2u);   /* ASL: 8 bits */
        coords = (uint16_t)(rom(io, 6u, (uint16_t)(B6_OAMCOORD_POINTERS + id2)) |
                            (rom(io, 6u, (uint16_t)(B6_OAMCOORD_POINTERS + id2 + 1u)) << 8));
    }
    for (;;) {
        uint8_t t = rom(io, 6u, (uint16_t)(set + c)), a, yi, xo;
        R(AOAM_TILES + x) = (uint8_t)(t + rom(io, 6u, (uint16_t)(B6_BS_TILES_ADD + stage)));
        a = (uint8_t)((R(Z10) & OBJECTS_RIGHT) ^ rom(io, 6u, (uint16_t)(set + c + 1u)));
        c = (uint8_t)(c + 2u);
        if ((a & 3u) == 2u) { a = (uint8_t)((a & ~3u) | rom(io, 6u, (uint16_t)(B6_BS_OAM_PALETTE + stage))); }
        R(AOAM_ATTRIBUTES + x) = a;
        yi = rom(io, 6u, (uint16_t)(coords + k));
        R(AOAM_Y + x) = (uint8_t)(R(Z0E) + rom(io, 6u, (uint16_t)(B6_OAM_YCOORD + yi)));
        xo = R(Z10) ? rom(io, 6u, (uint16_t)(B6_OAM_XRIGHTCOORD + yi))
                    : rom(io, 6u, (uint16_t)(B6_OAM_XLEFTCOORD + yi));
        R(AOAM_X + x) = (uint8_t)(xo + R(Z0F));
        x = (uint8_t)(x + 4u);
        if (x == 0xFCu || --n == 0u) { break; }
        ++k;
    }
    return x;
}

/* @boss_show_animation_no_coord_move: slot y drawn (slot 0 first clears
 * the OAM and draws from 0). */
static uint8_t boss_show_no_move(Mm1Front *fr, const Mm1FrontIO *io, uint8_t y, uint8_t x)
{
    R(Z0D) = R(AOBJECT_POINTER + y);
    R(Z0E) = R(AOBJECT_YCOORD + y);
    R(Z0F) = R(AOBJECT_XCOORD + y);
    R(Z10) = R(AOBJECT_FLAG + y);
    if (y == 0u) { init_sprites(fr, 0u, 0x40u); x = 0u; }
    return boss_show_regular_common(fr, io, x);
}

/* @boss_show_animation_ycoord_only: slot y falls (speed down $20 a frame). */
static uint8_t boss_show_ycoord_only(Mm1Front *fr, const Mm1FrontIO *io, uint8_t y, uint8_t x)
{
    unsigned v;
    v = (unsigned)R(AOBJECT_YCOORD_FRAC + y) - R(AOBJECT_YSPEED_FRAC + y);
    R(AOBJECT_YCOORD_FRAC + y) = (uint8_t)v;
    R(AOBJECT_YCOORD + y) = (uint8_t)(R(AOBJECT_YCOORD + y) - R(AOBJECT_YSPEED + y) - ((v >> 8) & 1u));
    v = (unsigned)R(AOBJECT_YSPEED_FRAC + y) - 0x20u;
    R(AOBJECT_YSPEED_FRAC + y) = (uint8_t)v;
    R(AOBJECT_YSPEED + y) = (uint8_t)(R(AOBJECT_YSPEED + y) - ((v >> 8) & 1u));
    return boss_show_no_move(fr, io, y, x);
}

/* @boss_show_animation: slot 0 moves by slot 1's x (a speed) and falls. */
static uint8_t boss_show_animation(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned v = (unsigned)R(AOBJECT_XCOORD_FRAC) + R(AOBJECT_XCOORD_FRAC + 1u);
    R(AOBJECT_XCOORD_FRAC) = (uint8_t)v;
    R(AOBJECT_XCOORD) = (uint8_t)(R(AOBJECT_XCOORD) + R(AOBJECT_XCOORD + 1u) + (v >> 8));
    return boss_show_ycoord_only(fr, io, 0u, 0u);
}

/* @attributes: the cursor frame's palette (and the other frames' back). */
static void ss_attributes(Mm1Front *fr, const Mm1FrontIO *io, uint8_t pal)
{
    uint8_t lo = rom(io, 6u, (uint16_t)(B6_SS_LO_ATTRIBUTES + R(M1R_CURRENT_STAGE)));
    unsigned y;
    R(Z0C) = pal;
    for (y = 0u; y < 6u; ++y) {
        unsigned x = y * 4u;
        R(ASCREEN_ATTR_ADDR + 1u + x) = (uint8_t)(lo + rom(io, 6u, (uint16_t)(B6_SS_LO_ADD_ATTRIBUTES + y)));
        R(ASCREEN_ATTR_DATA + 1u + x) = (uint8_t)(~R(ASCREEN_ATTR_DATA + x) & pal);
    }
    R(ASCREEN_ATTR_DATA + 0x19u) = pal;
    R(ASCREEN_ATTR_DATA + 0x1Du) = pal;
    R(ASCREEN_ATTR_DATA + 0x21u) = (uint8_t)(pal & 0x0Fu);
    R(ASCREEN_ATTR_DATA + 0x25u) = (uint8_t)(pal & 0x0Fu);
    R(ZSCREEN_UPDATE_FLAG) = ((R(M1R_GOT_WEAPON) & 0x7Eu) == 0x7Eu) ? 0x86u : 0x8Au;
}

/* @print_string: count letters of string s, one each 5 frames, through the
 * attribute queue (entry 0: mask 0, the letter or'ed in). */
static void ss_print_string(Mm1Front *fr, const Mm1FrontIO *io, uint8_t s, uint8_t count)
{
    uint16_t p = (uint16_t)(rom(io, 6u, (uint16_t)(B6_SS_STRING + s * 2u)) |
                            (rom(io, 6u, (uint16_t)(B6_SS_STRING + s * 2u + 1u)) << 8));
    uint8_t y = 0u;
    R(AOBJECT_FLAG) = s;
    R(AOBJECT_FRAMESET_T) = count;
    while ((int8_t)--R(AOBJECT_FRAMESET_T) >= 0) {
        R(ZTIMER) = 5u;
        R(ASCREEN_ATTR_DATA + 1u) = rom(io, 6u, (uint16_t)(p + y));
        R(ZSCREEN_UPDATE_FLAG) = 0x81u;
        R(ASCREEN_ATTR_ADDR + 1u)++;
        ++y;
        do { nmi_wait(fr, io); } while (--R(ZTIMER) != 0u);
    }
}

/* @loop_20: y digits (tiles z0C+y .. z0C+1) from OAM offset x, right to
 * left from aobject_xcoord, 8 px apart. */
static uint8_t ss_digits(Mm1Front *fr, uint8_t x, uint8_t y)
{
    do {
        R(AOAM_Y + x) = R(AOBJECT_YCOORD);
        R(AOAM_X + x) = R(AOBJECT_XCOORD);
        R(AOBJECT_XCOORD) = (uint8_t)(R(AOBJECT_XCOORD) - 8u);
        R(AOAM_TILES + x) = R(Z0C + y);
        R(AOAM_ATTRIBUTES + x) = 0x01u;
        x = (uint8_t)(x + 4u);
    } while (--y != 0u);
    return x;
}

/* @print_thousand */
static uint8_t ss_print_thousand(Mm1Front *fr, uint8_t y)
{
    R(AOBJECT_XCOORD) = 0x98u;
    return ss_digits(fr, 0x50u, y);
}

/* @bombman: Bomb Man's show juggles a bomb (slot 2). */
static void ss_bombman(Mm1Front *fr, const Mm1FrontIO *io, uint8_t x)
{
    uint8_t t = R(ZTIMER);
    R(M1R_CURRENT_STAGE) = (uint8_t)(R(M1R_CURRENT_STAGE) - 2u);
    if (t == 0x48u) {                                        /* @throw_bomb */
        R(AOBJECT_POINTER + 2u) = 0x56u;
        R(AOBJECT_YCOORD_FRAC + 2u) = 0u;
        R(AOBJECT_YCOORD + 2u) = 0x64u;
        R(AOBJECT_YSPEED + 2u) = 0x02u;
        R(AOBJECT_YSPEED_FRAC + 2u) = 0u;
        R(AOBJECT_FLAG + 2u) = OBJECTS_RIGHT;
        (void)boss_show_ycoord_only(fr, io, 2u, x);
    } else if (t > 0x48u || t < 0x28u) {                     /* @regular */
        R(Z0D) = 0x56u;  R(Z0E) = 0x67u;  R(Z0F) = 0x68u;
        R(AOBJECT_XCOORD + 2u) = 0x68u;
        R(Z10) = 0x40u;
        (void)boss_show_regular_common(fr, io, x);
    } else {
        (void)boss_show_ycoord_only(fr, io, 2u, x);          /* @throw_bomb_common */
    }
    R(M1R_CURRENT_STAGE) = (uint8_t)(R(M1R_CURRENT_STAGE) + 2u);
}

/* _init_stage_select: the select screen's CHR, 10 runs of whole pages. */
static void init_stage_select(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned i;
    bankswitch(fr, 6u);
    ppu_at(io, 0x00u, 0x00u);
    for (i = 0u; i < 10u; ++i) {
        uint8_t b = rom(io, 7u, (uint16_t)(B7_INIT_SS_TILES + i * 2u));
        uint8_t pages = rom(io, 7u, (uint16_t)(B7_INIT_SS_TILES + i * 2u + 1u));
        uint16_t src = (uint16_t)(rom(io, 7u, (uint16_t)(B7_INIT_SS_TILES_ADDR + i * 2u)) |
                                  (rom(io, 7u, (uint16_t)(B7_INIT_SS_TILES_ADDR + i * 2u + 1u)) << 8));
        bankswitch(fr, b);
        do {
            unsigned y;
            for (y = 0u; y < 256u; ++y) { io->ppu_write(io->user, mem(fr, io, (uint16_t)(src + y))); }
            src = (uint16_t)(src + 0x100u);
        } while (--pages != 0u);
    }
    bankswitch(fr, 6u);
}

/* ── Dr. Wily's show: his tiles streamed in, then the UFO ─────────────── */

/* @boss_show_dr_wily_draw_tiles: 16 bytes a frame (48 times) from bank 2
 * $BA00 on to the sprite tiles from $0800, through the NMI's object tile
 * upload. */
static void ss_dr_wily_draw_tiles(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned v, k;
    uint16_t src;
    if (R(ZTILES_ADDRESS) == 0x30u) { return; }
    v = (unsigned)R(ZOBJECT_POINTER) + 0x10u;
    R(ZOBJECT_POINTER) = (uint8_t)v;
    R(ZTILES_UPDATE_20) = (uint8_t)(R(ZTILES_UPDATE_20) + (v >> 8));
    src = (uint16_t)(R(ZOBJECT_POINTER) | (R(ZTILES_UPDATE_20) << 8));
    v = (unsigned)R(AOBJECT_PPU_ADDRESS + 1u) + 0x10u;
    R(AOBJECT_PPU_ADDRESS + 1u) = (uint8_t)v;
    R(AOBJECT_PPU_ADDRESS) = (uint8_t)(R(AOBJECT_PPU_ADDRESS) + (v >> 8));
    for (k = 0u; k < 16u; ++k) { R(AOBJECT_PPU_DATA + k) = rom(io, 2u, (uint16_t)(src + k)); }   /* _object_tiles_prewrite */
    R(ZOBJ_TILES_SIZE) = 0x10u;
    R(ZTILES_ADDRESS)++;
}

/* _object_frameset_timer: the frame counter (low nibble) against the set's
 * delay, then the frame (high nibble) against its last. */
static void object_frameset_timer(Mm1Front *fr, const Mm1FrontIO *io, uint16_t set, uint8_t x)
{
    uint8_t b = rom(io, 6u, set), t = R(AOBJECT_FRAMESET_T + x);
    if ((t & 0x0Fu) < (b & 0x0Fu)) {
        R(AOBJECT_FRAMESET_T + x) = (uint8_t)(t + 1u);
        if (R(AOBJECT_FRAMESET_T + x) != 0u) { return; }
        t = 0u;
    }
    R(AOBJECT_FRAMESET_T + x) = ((t & 0xF0u) >= (b & 0xF0u)) ? 0u : (uint8_t)((t & 0xF0u) + 0x10u);
}

/* _draw_object for a non-enemy object (the UFO and Dr. Wily): its frameset
 * ($8186 + pointer + timer's high nibble) animated, drawn from OAM offset
 * z0D.  Returns 0 when OAM is full (MM1 then abandons the pass). */
static int draw_object(Mm1Front *fr, const Mm1FrontIO *io, uint8_t x)
{
    uint16_t set, spr, coords;
    uint8_t id, n, k = 0u, y = 2u, z0f, z11, o;
    if (R(AOBJECT_YCOORD + x) == 0xF8u) { return 1; }
    if (R(AOBJECT_POINTER + x) == 0xFFu) { return 1; }    /* (no enemies here) */
    id = (uint8_t)((R(AOBJECT_TIMER + x) >> 4) + R(AOBJECT_POINTER + x));
    set = (uint16_t)(rom(io, 6u, (uint16_t)(B6_OAM_FRAMESET_POINTERS + id * 2u)) |
                     (rom(io, 6u, (uint16_t)(B6_OAM_FRAMESET_POINTERS + id * 2u + 1u)) << 8));
    id = rom(io, 6u, (uint16_t)(set + (R(AOBJECT_FRAMESET_T + x) >> 4) + 1u));
    if (R(AOBJECT_FROZEN_T + x) == 0u) {
        uint8_t t = R(AOBJECT_TIMER + x);
        if (t != 0u) {
            if ((t & 0x0Fu) == 1u || --R(AOBJECT_TIMER + x) == 0u) { R(AOBJECT_TIMER + x) = 0u; }
        }
        object_frameset_timer(fr, io, set, x);
    }
    spr = (uint16_t)(rom(io, 6u, (uint16_t)(B6_OAM_SPRITES_POINTERS + id * 2u)) |
                     (rom(io, 6u, (uint16_t)(B6_OAM_SPRITES_POINTERS + id * 2u + 1u)) << 8));
    n = rom(io, 6u, spr);
    {
        uint8_t id2 = (uint8_t)(rom(io, 6u, (uint16_t)(spr + 1u)) * 2u);
        coords = (uint16_t)(rom(io, 6u, (uint16_t)(B6_OAMCOORD_POINTERS + id2)) |
                            (rom(io, 6u, (uint16_t)(B6_OAMCOORD_POINTERS + id2 + 1u)) << 8));
    }
    z0f = (uint8_t)(R(AOBJECT_XCOORD + x) - R(ZSCREEN_XCOORD));
    z11 = (uint8_t)(R(AOBJECT_FLAG + x) & OBJECTS_RIGHT);
    o = R(Z0D);                                          /* (z13 = 0: foreground) */
    while (n-- != 0u) {
        uint8_t yi, oy, ox;
        unsigned v;
        int shown;
        R(AOAM_TILES + o) = rom(io, 6u, (uint16_t)(spr + y));
        R(AOAM_ATTRIBUTES + o) = (uint8_t)(rom(io, 6u, (uint16_t)(spr + y + 1u)) ^ z11);
        y = (uint8_t)(y + 2u);
        yi = rom(io, 6u, (uint16_t)(coords + k));
        oy = rom(io, 6u, (uint16_t)(B6_OAM_YCOORD + yi));
        v = (unsigned)oy + R(AOBJECT_YCOORD + x);
        shown = (oy & 0x80u) ? (v > 0xFFu) : (v <= 0xFFu);
        if (shown) {
            R(AOAM_Y + o) = (uint8_t)v;
            ox = z11 ? rom(io, 6u, (uint16_t)(B6_OAM_XRIGHTCOORD + yi))
                     : rom(io, 6u, (uint16_t)(B6_OAM_XLEFTCOORD + yi));
            v = (unsigned)ox + z0f;
            shown = (ox & 0x80u) ? (v > 0xFFu) : (v <= 0xFFu);
        }
        if (!shown) {
            R(AOAM_Y + o) = 0xF8u;
        } else {
            R(AOAM_X + o) = (uint8_t)v;
            o = (uint8_t)(o + 4u);
            if (o == 0xFCu) { return 0; }
        }
        ++k;
    }
    R(Z0D) = o;
    return 1;
}

/* @draw_ufo_dr_wily_objects: slots 0-2 into a cleared OAM. */
static void ss_draw_ufo(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint8_t x;
    R(Z0D) = 0u;
    init_sprites(fr, 0u, 0x40u);
    for (x = 0u; x < 3u; ++x) { if (!draw_object(fr, io, x)) { break; } }
}

/* @ufo_move_coord: the UFO (slot 0) and Dr. Wily in it (slot 1, 16 px
 * below) move by (z05.z04, z07.z06). */
static void ss_ufo_move(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned v = (unsigned)R(AOBJECT_XCOORD_FRAC) + R(Z04);
    R(AOBJECT_XCOORD_FRAC) = R(AOBJECT_XCOORD_FRAC + 1u) = (uint8_t)v;
    R(AOBJECT_XCOORD) = R(AOBJECT_XCOORD + 1u) = (uint8_t)(R(AOBJECT_XCOORD) + R(Z05) + (v >> 8));
    v = (unsigned)R(AOBJECT_YCOORD_FRAC) + R(0x06u);
    R(AOBJECT_YCOORD_FRAC) = R(AOBJECT_YCOORD_FRAC + 1u) = (uint8_t)v;
    R(AOBJECT_YCOORD) = (uint8_t)(R(AOBJECT_YCOORD) + R(0x07u) + (v >> 8));
    R(AOBJECT_YCOORD + 1u) = (uint8_t)(R(AOBJECT_YCOORD) + 0x10u);
    ss_draw_ufo(fr, io);
}

/* @ufo_(not_)leaving_animation: sprites past the right edge ($C8+), or
 * short of $38 on the way out, are hidden. */
static void ss_ufo_step(Mm1Front *fr, const Mm1FrontIO *io, uint8_t z04, uint8_t z05,
                        uint8_t z06, uint8_t z07, int leaving)
{
    int x;
    R(Z04) = z04;  R(Z05) = z05;  R(0x06u) = z06;  R(0x07u) = z07;
    ss_ufo_move(fr, io);
    for (x = 0x6C; x >= 0; x -= 4) {
        uint8_t ox = R(AOAM_X + (unsigned)x);
        if (leaving ? (ox < 0x38u) : (ox >= 0xC8u)) { R(AOAM_Y + (unsigned)x) = 0xF8u; }
    }
    nmi_wait(fr, io);
}

/* @wily_animated: Dr. Wily jumps into his UFO and flies off. */
static void ss_wily_animated(Mm1Front *fr, const Mm1FrontIO *io)
{
    int x;
    for (x = 0x1F; x >= 0; --x) { R(AOBJECT_YCOORD + (unsigned)x) = 0xF8u; }
    R(ZPAL_ALTERNATIVE) = R(ZPAL_ORIGINAL) = (uint8_t)B6_BS_DR_WILY_PALETTES;
    R(ZPAL_ALTERNATIVE + 1u) = R(ZPAL_ORIGINAL + 1u) = (uint8_t)(B6_BS_DR_WILY_PALETTES >> 8);
    R(ZPAL_TYPE) = 0x20u;
    R(ZPAL_FLAG) = 0x01u;
    R(AOBJECT_POINTER + 2u) = 0x73u;
    R(AOBJECT_XCOORD + 2u) = 0x60u;
    R(AOBJECT_YCOORD + 2u) = 0x74u;
    R(AOBJECT_FLAG + 2u) = 0u;
    R(AOBJECT_FRAMESET_T + 2u) = 0u;
    R(AOBJECT_TIMER + 2u) = 0u;
    R(AOBJECT_FROZEN_T + 2u) = 0u;
    R(ZTIMER) = 0x60u;
    do { ss_draw_ufo(fr, io); nmi_wait(fr, io); } while (--R(ZTIMER) != 0u);
    R(AOBJECT_FRAMESET_T + 2u) = R(AOBJECT_FRAMESET_T) = R(AOBJECT_FRAMESET_T + 1u) = 0u;
    R(AOBJECT_TIMER) = R(AOBJECT_TIMER + 1u) = 0u;
    R(AOBJECT_FROZEN_T) = R(AOBJECT_FROZEN_T + 1u) = R(AOBJECT_FROZEN_T + 2u) = 0u;
    R(AOBJECT_FLAG) = 0u;
    R(AOBJECT_XCOORD_FRAC) = 0u;
    R(AOBJECT_YCOORD_FRAC) = 0u;
    R(AOBJECT_POINTER + 2u) = 0x71u;
    R(AOBJECT_XCOORD) = 0xE4u;
    R(AOBJECT_YCOORD) = 0x48u;
    R(AOBJECT_POINTER) = 0x74u;
    R(AOBJECT_POINTER + 1u) = 0x75u;
    track_queue(fr, T_WILY_UFO);
    do { ss_ufo_step(fr, io, 0x60u, 0x01u, 0u, 0u, 0); }            /* @ufo_picking_dr_wily */
    while (R(AOBJECT_XCOORD) < 0x5Fu || R(AOBJECT_XCOORD) >= 0x61u);
    do { ss_ufo_step(fr, io, 0u, 0u, 0x80u, 0u, 0); }               /* @ufo_landing */
    while (R(AOBJECT_YCOORD) < 0x6Cu);
    R(AOBJECT_FRAMESET_T + 1u) = 0u;
    R(AOBJECT_POINTER + 1u) = 0x76u;
    R(AOBJECT_FLAG + 2u) = OBJECTS_RIGHT;
    do {                                                            /* @ufo_prepare_leave */
        unsigned v = (unsigned)R(AOBJECT_YCOORD_FRAC) - 0x80u;
        R(AOBJECT_YCOORD_FRAC) = (uint8_t)v;
        R(AOBJECT_YCOORD) = (uint8_t)(R(AOBJECT_YCOORD) - ((v >> 8) & 1u));
        ss_draw_ufo(fr, io);
        nmi_wait(fr, io);
    } while (R(AOBJECT_YCOORD) >= 0x50u);
    R(ZTIMER) = 0x40u;
    do {                                                            /* Dr. Wily hops */
        if ((R(ZTIMER) & 7u) == 0u) {
            R(AOBJECT_YCOORD + 2u) = (uint8_t)(R(AOBJECT_YCOORD + 2u) + ((R(ZTIMER) & 8u) ? 0x02u : 0xFCu));
        }
        ss_draw_ufo(fr, io);
        nmi_wait(fr, io);
    } while (--R(ZTIMER) != 0u);
    R(AOBJECT_YCOORD + 2u) = 0x70u;
    R(AOBJECT_POINTER + 2u) = 0x72u;
    R(ZTIMER) = 0x20u;
    do { ss_draw_ufo(fr, io); nmi_wait(fr, io); } while (--R(ZTIMER) != 0u);
    do {                                                            /* @ufo_prepare_go */
        unsigned v = (unsigned)R(AOBJECT_YCOORD_FRAC) + 0x80u;
        R(AOBJECT_YCOORD_FRAC) = (uint8_t)v;
        R(AOBJECT_YCOORD) = (uint8_t)(R(AOBJECT_YCOORD) + (v >> 8));
        ss_draw_ufo(fr, io);
        nmi_wait(fr, io);
    } while (R(AOBJECT_YCOORD) < 0x6Cu);
    R(AOBJECT_YCOORD + 2u) = 0xF8u;
    R(AOBJECT_POINTER + 1u) = 0x75u;
    do { ss_ufo_step(fr, io, 0u, 0u, 0x80u, 0xFFu, 0); }            /* @ufo_leave */
    while (R(AOBJECT_YCOORD) >= 0x48u);
    do { ss_ufo_step(fr, io, 0x60u, 0x01u, 0u, 0u, 1); }            /* @animated_done */
    while (R(AOBJECT_XCOORD) < 0x1Bu || R(AOBJECT_XCOORD) >= 0x1Du);
}

/* @mainloop_1's body: frame s (6x6; a beaten boss's portrait tile $21
 * blanked), its name under it (the next 7 letters of the string table, z0D)
 * and its two attribute bytes. */
static void ss_draw_frame(Mm1Front *fr, const Mm1FrontIO *io, uint8_t s0)
{
    unsigned i, row;
    R(Z0C) = s0;
    {
        uint8_t s = R(Z0C), y = 0u, clear, name;
        uint16_t at = (uint16_t)(rom(io, 6u, (uint16_t)(B6_FRAME_COORD + s * 2u)) |
                                 (rom(io, 6u, (uint16_t)(B6_FRAME_COORD + s * 2u + 1u)) << 8));
        clear = (s == STAGE_WILY1) ? 0u
              : (uint8_t)(R(M1R_GOT_WEAPON) & rom(io, 6u, (uint16_t)(B6_SS_CLEAR_FLAGS + s)));
        for (row = 0u; row < 6u; ++row) {
            ppu_at(io, (uint8_t)(at >> 8), (uint8_t)at);
            for (i = 0u; i < 6u; ++i) {
                uint8_t t = 0u;
                if (s < STAGE_GUTSMAN) { t = rom(io, 6u, (uint16_t)(B6_FRAME_REGULAR + y)); }
                if (t == 0u && s <= STAGE_GUTSMAN) { t = rom(io, 6u, (uint16_t)(B6_FRAME_GUTSMAN + y)); }
                if (t == 0u) { t = rom(io, 6u, (uint16_t)(B6_FRAME_DR_WILY + y)); }
                if (t == 0x21u && clear != 0u) { t = 0x00u; }   /* a beaten boss's portrait goes */
                io->ppu_write(io->user, t);
                ++y;
            }
            at = (uint16_t)(at + 0x20u);
        }
        ppu_at(io, (uint8_t)(at >> 8), (uint8_t)at);           /* the name, under it */
        name = R(Z0D);
        for (i = 0u; i < 7u; ++i) { io->ppu_write(io->user, rom(io, 6u, (uint16_t)(B6_SS_STRING_TABLE + name + i))); }
        R(Z0D) = (uint8_t)(name + 7u);
        ppu_at(io, 0x23u, (uint8_t)(rom(io, 6u, (uint16_t)(B6_SS_LO_ATTRIBUTES + s)) + 8u));
        io->ppu_write(io->user, 0x88u);                        /* 0, 2, 0, 2 */
        io->ppu_write(io->user, 0x22u);                        /* 2, 0, 2, 0 */
    }
}

/* @start .. @init_stage_common: the picked boss's show on the other
 * nametable -- the leap, the pose, the name and CLEAR POINTS typed out, the
 * points roll (and Dr. Wily's UFO) -- then the screen off. */
static void ss_boss_show(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned i;
    uint8_t x;
        uint8_t s = R(M1R_CURRENT_STAGE);
        unsigned k = s * 4u;
        track_queue(fr, T_PRESS_START);
        track_queue(fr, T_BOSS_SHOW);
        R(ZSCREEN)++;
        R(ZTIMER) = 0u;
        R(ZPAL_FLAG) = 0x48u;
        R(ZPAL_ALTERNATIVE) = (uint8_t)B6_BS_FLASH_ALTERNATIVE;
        R(ZPAL_ALTERNATIVE + 1u) = (uint8_t)(B6_BS_FLASH_ALTERNATIVE >> 8);
        R(ZPAL_ORIGINAL) = (uint8_t)B6_BS_FLASH_ORIGINAL;
        R(ZPAL_ORIGINAL + 1u) = (uint8_t)(B6_BS_FLASH_ORIGINAL >> 8);
        R(ZPAL_TYPE) = 0x10u;
        R(AOBJECT_YSPEED) = rom(io, 6u, (uint16_t)(B6_BS_SPEED + k));
        R(AOBJECT_YSPEED_FRAC) = rom(io, 6u, (uint16_t)(B6_BS_SPEED + k + 1u));
        R(AOBJECT_XCOORD + 1u) = rom(io, 6u, (uint16_t)(B6_BS_SPEED + k + 2u));
        R(AOBJECT_XCOORD_FRAC + 1u) = rom(io, 6u, (uint16_t)(B6_BS_SPEED + k + 3u));
        R(AOBJECT_YCOORD) = rom(io, 6u, (uint16_t)(B6_SS_OBJECTS + k + 1u));
        R(AOBJECT_YCOORD_FRAC) = 0u;
        R(AOBJECT_XCOORD) = rom(io, 6u, (uint16_t)(B6_SS_OBJECTS + k + 2u));
        R(AOBJECT_XCOORD_FRAC) = 0u;
        R(AOBJECT_FLAG) = rom(io, 6u, (uint16_t)(B6_SS_OBJECTS + k + 3u));
        R(AOBJECT_POINTER) = rom(io, 6u, (uint16_t)(B6_BS_ID + s));
        do {                                                   /* @loop_16: the leap */
            if (s == STAGE_GUTSMAN && R(ZTIMER) < 8u) {
                (void)boss_show_no_move(fr, io, 0u, 0u);
            } else {
                if (s == STAGE_GUTSMAN) { R(AOBJECT_POINTER) = 0x53u; }
                (void)boss_show_animation(fr, io);
            }
            nmi_wait(fr, io);
        } while (++R(ZTIMER) != 0x40u);
        R(ZTIMER) = 3u;                                        /* the landing */
        R(AOBJECT_POINTER) = rom(io, 6u, (uint16_t)(B6_BS_LANDING_ID + s));
        R(AOBJECT_FLAG) = OBJECTS_RIGHT;
        do { (void)boss_show_no_move(fr, io, 0u, 0u); nmi_wait(fr, io); } while (--R(ZTIMER) != 0u);
        R(AOBJECT_PPU_ADDRESS) = 0x07u;
        R(ZTILES_UPDATE_20) = 0xB9u;
        R(AOBJECT_PPU_ADDRESS + 1u) = 0xF0u;
        R(ZOBJECT_POINTER) = 0xF0u;
        R(ZTILES_ADDRESS) = 0u;
        R(AOBJECT_FRAMESET_T) = 0u;
        R(AOBJECT_TIMER) = 0u;
        R(ZTIMER) = 0x78u;
        do {                                                   /* @loop_17: the pose */
            uint16_t a = (uint16_t)(rom(io, 6u, (uint16_t)(B6_SS_ANIMATION + s * 2u)) |
                                    (rom(io, 6u, (uint16_t)(B6_SS_ANIMATION + s * 2u + 1u)) << 8));
            uint8_t y = (uint8_t)(R(AOBJECT_TIMER) * 2u), v;
            v = rom(io, 6u, (uint16_t)(a + y));
            if (v == 0xFFu) { y = 0u; R(AOBJECT_TIMER) = 0u; v = rom(io, 6u, a); }
            R(AOBJECT_POINTER) = v;
            R(AOBJECT_FRAMESET_T)++;
            if (R(AOBJECT_FRAMESET_T) == rom(io, 6u, (uint16_t)(a + y + 1u))) {
                R(AOBJECT_FRAMESET_T) = 0u;
                R(AOBJECT_TIMER)++;
            }
            x = boss_show_no_move(fr, io, 0u, 0u);
            if (s == STAGE_BOMBMAN) { ss_bombman(fr, io, x); }
            else if (s == STAGE_WILY1) { ss_dr_wily_draw_tiles(fr, io); }
            nmi_wait(fr, io);
        } while (--R(ZTIMER) != 0u);
        /* the name, then CLEAR POINTS, typed out */
        R(ASCREEN_ATTR_ADDR) = 0x25u;
        R(ASCREEN_ATTR_ADDR + 1u) = 0x90u;
        R(ASCREEN_ATTR_DATA) = 0u;
        ss_print_string(fr, io, s, 7u);
        R(ASCREEN_ATTR_ADDR + 1u) = 0xD0u;
        ss_print_string(fr, io, 9u, 0x0Cu);
        R(AOBJECT_XCOORD) = 0xB0u;
        R(AOBJECT_YCOORD) = 0x80u;
        R(Z0D) = R(Z0E) = R(Z0F) = 0xF0u;
        (void)ss_digits(fr, 0x44u, 3u);
        /* the points roll ($F0 + carry: the SBC in @loop_20 left it set) */
        R(ZTIMER) = (uint8_t)((R(ZNMI_FRAME) & 0x0Fu) + 0x28u + 1u);
        R(AOBJECT_FRAMESET_T) = 0xFFu;
        do {
            uint8_t a, ox;
            R(AOBJECT_FRAMESET_T)++;
            a = R(AOBJECT_FRAMESET_T);
            if (a == 5u) { a = 0xFBu; }
            else if (a == 6u) { R(AOBJECT_FRAMESET_T) = 0u; a = 0u; }
            R(Z0D) = (uint8_t)(a + 0xF5u);
            ox = ss_print_thousand(fr, 2u);
            R(AOAM_Y + ox) = 0xF8u;
            if ((R(ZNMI_FRAME) & 3u) == 0u) { track_queue(fr, T_POINTS); }
            nmi_wait(fr, io);
        } while (--R(ZTIMER) != 0u);
        if (s == STAGE_WILY1) {
            R(AOBJECT_FRAMESET_T) = 0x0Fu;
            R(Z0E) = 0xF0u;
            R(Z0D) = 0xF2u;
            (void)ss_print_thousand(fr, 3u);
        } else if (R(AOBJECT_FRAMESET_T) == 5u) {
            R(Z0D) = 0xF1u;
            (void)ss_print_thousand(fr, 3u);
        }
        R(ZCLEAR_POINTS) = (uint8_t)((R(AOBJECT_FRAMESET_T) + 5u) * 10u);
        for (i = 0u; i < 0x48u; ++i) { nmi_wait(fr, io); }
        if (s == STAGE_WILY1) { ss_wily_animated(fr, io); }
        /* @init_stage_common */
        track_queue(fr, T_MUTE_SFX);
        track_queue(fr, T_MUTE_MUSIC);
        nmi_wait(fr, io);
        nmi_wait(fr, io);
        R(ZSCREEN)--;
        R(ZPPU_CTRL) &= 0x7Fu;
        R(ZPPU_MASK) &= 0x06u;
}

/* _stage_select (after _init_stage_select): returns with zcurrent_stage. */
static void stage_select(Mm1Front *fr, const Mm1FrontIO *io)
{
    int all_clear = (R(M1R_GOT_WEAPON) & 0x7Eu) == 0x7Eu;
    uint8_t c, x;
    unsigned i;

    /* both nametables: tiles $20, attributes 0 */
    ppu_at(io, 0x20u, 0x00u);
    for (c = 0u; c < 2u; ++c) {
        for (i = 0u; i < 15u * 64u; ++i) { io->ppu_write(io->user, 0x20u); }
        for (i = 0u; i < 64u; ++i) { io->ppu_write(io->user, 0x00u); }
    }
    ppu_at(io, 0x27u, 0xD0u);
    for (i = 0u; i < 8u; ++i) { io->ppu_write(io->user, 0x50u); }
    for (i = 0u; i < 8u; ++i) { io->ppu_write(io->user, 0x55u); }
    for (i = 0u; i < 8u; ++i) { io->ppu_write(io->user, 0x05u); }

    /* the frames (portraits), names and frame attributes: 6, or 7 with
     * Dr. Wily's once all six are beaten */
    R(Z0C) = 0u;
    R(Z0D) = 0u;
    for (;;) {
        ss_draw_frame(fr, io, R(Z0C));
        R(Z0C) = (uint8_t)(R(Z0C) + 1u);
        if (R(Z0C) == (all_clear ? 7u : 6u)) { break; }
    }
    ppu_at(io, 0x23u, 0xCCu);
    io->ppu_write(io->user, 0xCCu);                            /* 0, 3, 0, 3 */
    io->ppu_write(io->user, 0x33u);                            /* 3, 0, 3, 0 */
    if (!all_clear) {                                          /* the centre's text */
        unsigned q = 0u;                                       /* X, from the table's start */
        for (i = 0u; i < 4u; ++i) {
            ppu_at(io, rom(io, 6u, (uint16_t)(B6_SS_SELECT_STAGE + q)),
                   rom(io, 6u, (uint16_t)(B6_SS_SELECT_STAGE + q + 1u)));
            q += 2u;
            do { io->ppu_write(io->user, rom(io, 6u, (uint16_t)(B6_SS_SELECT_STAGE + q))); ++q; }
            while ((q & 7u) != 0u);
        }
    }
    /* @all_clear: the palettes (Guts Man's frame greyed once he is beaten) */
    R(ZPAL_ADDRESS) = (uint8_t)B6_SS_REGULAR_PALETTES;
    R(ZPAL_ADDRESS + 1u) = (uint8_t)(B6_SS_REGULAR_PALETTES >> 8);
    palette_update_do(fr, io, 0x20u);
    if (R(M1R_GOT_WEAPON) & 0x08u) {                           /* stage_gutsman_clear */
        R(ZPAL_ADDRESS) = (uint8_t)B6_SS_GUTSMAN_PALETTES;
        R(ZPAL_ADDRESS + 1u) = (uint8_t)(B6_SS_GUTSMAN_PALETTES >> 8);
        palette_update_do(fr, io, 0x10u);
    }
    /* the six bosses, standing in their frames */
    init_sprites(fr, 0u, 0x40u);
    x = 4u;
    R(M1R_CURRENT_STAGE) = 0u;
    do {
        unsigned k, yy = R(M1R_CURRENT_STAGE) * 4u;
        for (k = 0u; k < 4u; ++k) { R(Z0D + k) = rom(io, 6u, (uint16_t)(B6_SS_OBJECTS + yy + k)); }
        x = boss_show_regular_common(fr, io, x);
        R(M1R_CURRENT_STAGE)++;
    } while (R(M1R_CURRENT_STAGE) != STAGE_WILY1);
    track_queue(fr, T_STAGE_SELECT);
    R(ZSCREEN) = 0u;
    R(ZSCREEN_XCOORD) = 0u;
    R(ZPPU_CTRL) |= 0x80u;
    R(M1R_CURRENT_STAGE) = 0u;
    R(ZNMI_FRAME) = 0u;
    for (i = 0u; i < 10u; ++i) {
        R(ASCREEN_ATTR_ADDR + i * 4u) = 0x23u;
        R(ASCREEN_ATTR_DATA + i * 4u) = rom(io, 6u, (uint16_t)(B6_SS_ATTRIBUTES + i));
    }
    for (i = 0u; i < 4u; ++i) {
        R(ASCREEN_ATTR_ADDR + 0x19u + i * 4u) = rom(io, 6u, (uint16_t)(B6_SS_DR_WILY_LO_ATTR + i));
    }
    ss_attributes(fr, io, 0x55u);

    for (;;) {                                                 /* @mainloop_2 */
        uint8_t p;
        nmi_wait(fr, io);
        p = (uint8_t)(R(ZJOY1_PRESSED_BITS) & (START_BUTTON | LEFT_BUTTON | RIGHT_BUTTON));
        if (p != 0u) {
            uint8_t y;
            if ((p & (LEFT_BUTTON | RIGHT_BUTTON)) == 0u) { break; }   /* Start */
            ss_attributes(fr, io, 0x00u);
            y = (uint8_t)(R(M1R_CURRENT_STAGE) * 2u + ((p & RIGHT_BUTTON) ? 0u : 1u));
            if (all_clear) { y = (uint8_t)(y + 0x0Cu); }
            R(M1R_CURRENT_STAGE) = rom(io, 6u, (uint16_t)(B6_SS_LEFT_RIGHT + y));
            R(ZNMI_FRAME) = 0xFFu;
            track_queue(fr, T_SELECT);
            continue;
        }
        if ((R(ZNMI_FRAME) & 0x0Fu) == 0u) {                  /* the cursor blinks */
            ss_attributes(fr, io, (R(ZNMI_FRAME) & 0x10u) ? 0x00u : 0x55u);
        }
    }

    ss_boss_show(fr, io);          /* @start: the boss's show */
}

int mm1_front_stage_select(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned x;
    if (fr == NULL || io == NULL) { return 0; }
    for (x = 0u; x < 8u; ++x) { R(ZMEGAMAN_HP + x) = 0x1Cu; }   /* _back_to_stage_select */
    if (R(M1R_STAGE_SELECT) == 0u) {
        init_stage_select(fr, io);
        stage_select(fr, io);
        bankswitch(fr, 5u);
    }
    return R(M1R_CURRENT_STAGE);
}

/* ── The Mega Game select's MM1 band (M9, path 2; NOT MM1 code) ────────────
 * MM1's stage select drawn as its own code draws it, into the caller's PPU:
 * the select CHR, both nametables cleared, all seven frames with their
 * names (Dr. Wily's too, whatever is beaten) and attributes, the palettes,
 * and the six bosses' faces in OAM ($0200 of MM1's RAM, from offset 4). */
void mm1_front_draw_cells(Mm1Front *fr, const Mm1FrontIO *io, uint8_t got,
                          uint8_t face_first[7], uint8_t face_count[7],
                          uint8_t col[7], uint8_t row[7])
{
    uint8_t saved, c, x, st;
    unsigned i;
    if (fr == NULL || io == NULL) { return; }
    saved = R(M1R_GOT_WEAPON);
    st = R(M1R_CURRENT_STAGE);
    R(M1R_GOT_WEAPON) = got;
    init_stage_select(fr, io);
    ppu_at(io, 0x20u, 0x00u);
    for (c = 0u; c < 2u; ++c) {
        for (i = 0u; i < 15u * 64u; ++i) { io->ppu_write(io->user, 0x20u); }
        for (i = 0u; i < 64u; ++i) { io->ppu_write(io->user, 0x00u); }
    }
    R(Z0D) = 0u;
    for (c = 0u; c < 7u; ++c) {
        uint16_t at = (uint16_t)(rom(io, 6u, (uint16_t)(B6_FRAME_COORD + c * 2u)) |
                                 (rom(io, 6u, (uint16_t)(B6_FRAME_COORD + c * 2u + 1u)) << 8));
        ss_draw_frame(fr, io, c);
        col[c] = (uint8_t)((at - 0x2000u) & 31u);
        row[c] = (uint8_t)((at - 0x2000u) >> 5);
    }
    R(ZPAL_ADDRESS) = (uint8_t)B6_SS_REGULAR_PALETTES;
    R(ZPAL_ADDRESS + 1u) = (uint8_t)(B6_SS_REGULAR_PALETTES >> 8);
    palette_update_do(fr, io, 0x20u);
    if (got & 0x08u) {
        R(ZPAL_ADDRESS) = (uint8_t)B6_SS_GUTSMAN_PALETTES;
        R(ZPAL_ADDRESS + 1u) = (uint8_t)(B6_SS_GUTSMAN_PALETTES >> 8);
        palette_update_do(fr, io, 0x10u);
    }
    init_sprites(fr, 0u, 0x40u);
    x = 4u;
    for (c = 0u; c < 6u; ++c) {
        unsigned k;
        R(M1R_CURRENT_STAGE) = c;
        for (k = 0u; k < 4u; ++k) { R(Z0D + k) = rom(io, 6u, (uint16_t)(B6_SS_OBJECTS + c * 4u + k)); }
        face_first[c] = (uint8_t)(x / 4u + 1u);           /* (aoam_y is OAM entry 1) */
        x = boss_show_regular_common(fr, io, x);
        face_count[c] = (uint8_t)(x / 4u + 1u - face_first[c]);
    }
    face_first[6] = face_count[6] = 0u;          /* Dr. Wily's face is his frame */
    R(M1R_CURRENT_STAGE) = st;
    R(M1R_GOT_WEAPON) = saved;
    bankswitch(fr, 5u);
}

/* ── MM1's ending (M9): engine/ending.asm on stage 11's map ─────────────────
 * With the slice of MM1's stage engine it runs on: the map's 32x32 blocks
 * drawn a column at a time as the screen scrolls (engine/objects_scrolling.asm,
 * home/update_stage_screen.asm, home/scrolling.asm), Mega Man moved and the
 * camera following (engine/objects_toward.asm, engine/objects_screen.asm),
 * and the whole sprite pass (home/sprites.asm). */

#define STAGE_ENDING            0x0Bu
#define ZOBJ_IN_PROCESS_SCREEN  0x20u
#define ZOBJ_IN_PROCESS_XSPEED  0x21u
#define ZOBJ_IN_PROCESS_X       0x22u
#define ZSCROLL_END_DIRECTION   0x26u
#define ZSCREEN_END_OF_LEFT     0x27u
#define ZSCREEN_END_OF_RIGHT    0x28u
#define ZSCROLL_DIRECTION_INDEX 0x29u
#define ZOBJECT_RAM_INDEX       0x2Fu
#define ZSPRITES_POINTER        0x54u
#define ZENDING_POINTER         0x5Au
#define ZENDING_LINES           0x5Cu
#define ZENDING_OBJPAL_INDEX    0x8Bu
#define ZENEMIES_INDEX          0x8Cu
#define ZOBJECTS_SCROLLING_FLAG 0x8Du
#define ZSPAWN_TILES_SIZE       0x92u
#define ZSPAWN_TILES_INDEX      0x93u
#define ZSTAGE_CLEAR_FLAG       0xBBu
#define ZENDING_FRAME           0xBDu
#define ZENDING_TIMER           0xBEu
#define ZENDING_SCREEN_FLAG     0xBFu
#define ZENDING_SPAWN_TILES     0xC0u
#define AOBJECT_SCREEN          0x460u
#define AOBJECT_XSPEED          0x4C0u
#define AOBJECT_XSPEED_FRAC     0x4E0u
#define AOBJECT_PALETTE         0x3E0u
#define AOBJECT_ID              0x6E0u
#define ASCREEN_PPU_ADDRESS     0x300u

#define B7_CKPT0_RESPAWN_ROOM   0xC2EBu
#define B7_CKPT0_YCOORD         0xC51Au
#define B7_SPAWN_TILES          0xC6B0u
#define B5_SCROLL_DIR_INDEX     0x93A0u
#define B5_ENEMIES_INDEX        0x93C3u
#define B5_TRACKS               0x9394u
#define BS_SCREEN_ID            0x8C00u
#define BS_SCREEN_PTRS          0x8C30u
#define BS_TSA_ATTRIBUTES       0x8300u
#define BS_SCROLL_SET           0x8C71u
#define B6_ENDING_SET           0xAE4Bu   /* ending_objects_and_palettes_set_table */
#define B6_ENDING_STRINGS       0xAEBBu   /* ending_string_table */
#define B6_ENDING_STRING_21     0xB0ABu

static uint8_t rol8(uint8_t *a, unsigned *c)
{
    unsigned n = ((unsigned)*a << 1) | *c;
    *c = (n >> 8) & 1u;
    *a = (uint8_t)n;
    return *a;
}

/* _xycoord_to_ppu_address: the block (z05 screen, z04 = column<<5 | row)
 * to its PPU address, queued at z0D. */
static uint8_t xycoord_to_ppu_address(Mm1Front *fr)
{
    uint8_t nt = 0x20u, at = 0x23u, x = R(Z0D);
    uint16_t v = (uint16_t)((R(Z04) & 0x1Fu) << 5);
    if (R(Z05) & 1u) { nt = 0x24u; at = 0x27u; }
    R(Z10) = nt;
    R(0x09u) = at;
    R(ASCREEN_PPU_ADDRESS + 1u + x) = (uint8_t)(((R(Z04) & 0xE0u) >> 3) | (v & 0xFFu));
    R(ASCREEN_PPU_ADDRESS + x) = (uint8_t)(nt | (v >> 8));
    return (uint8_t)(x + 2u);
}

/* _special_blockset_collision (map side): a removed-block ($84) or another
 * special block's type | $80 at (screen z0C, x z0D, y z0E), else 0. */
static uint8_t special_blockset_collision(Mm1Front *fr)
{
    uint8_t y = 0u;
    if (R(0x68u) != 0u) { return 0u; }                 /* zjoy1_force_pressed_flag */
    do {
        if (R(0x721u + y) != 0u) {
            uint8_t sc = R(0x722u + y);
            if (sc > R(Z0C)) { return 0u; }
            if (sc == R(Z0C) &&
                R(0x723u + y) <= R(Z0D) && (R(0x725u + y) == 0u || R(0x725u + y) > R(Z0D)) &&
                R(0x724u + y) <= R(Z0E) && (R(0x726u + y) == 0u || R(0x726u + y) > R(Z0E))) {
                if (R(ZOBJECT_RAM_INDEX) == 0u) { return (uint8_t)(R(0x721u + y) | 0x80u); }
                return (R(0x721u + y) == 4u) ? 0u : 1u;
            }
        }
        y = (uint8_t)(y + 6u);
    } while (y != 0u);
    return 0u;
}

/* _update_stage_screen: one 32x32 block of the map queued for the NMI. */
static void update_stage_screen(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint8_t x, id, sv0c = R(Z0C), sv0d = R(Z0D), sv0e = R(Z0E), c, y, k;
    uint16_t set;
    unsigned carry;
    bankswitch_stage(fr);
    R(ZSCREEN_UPDATE_FLAG)++;
    x = xycoord_to_ppu_address(fr);
    R(Z0C) = R(Z05);
    R(Z0D) = (uint8_t)(R(Z04) & 0xE0u);
    R(Z0E) = (uint8_t)((R(Z04) & 0x1Fu) << 3);
    c = special_blockset_collision(fr);
    R(Z0C) = sv0c;  R(Z0D) = sv0d;  R(Z0E) = sv0e;
    if (c == 0x84u) {                           /* a removed block: the room's filler */
        (void)io;
        id = 0x01u;
    } else {
        uint8_t sid = mem(fr, io, (uint16_t)(BS_SCREEN_ID + R(Z05)));
        uint16_t map = (uint16_t)(mem(fr, io, (uint16_t)(BS_SCREEN_PTRS + sid * 2u)) |
                                  (mem(fr, io, (uint16_t)(BS_SCREEN_PTRS + sid * 2u + 1u)) << 8));
        id = mem(fr, io, (uint16_t)(map + (R(Z04) >> 2)));
    }
    set = (uint16_t)(0x8000u + id * 4u);           /* _update_16x16tiles_screen */
    y = 0u;
    for (k = 0u; k < 2u; ++k) {
        uint8_t j;
        for (j = 0u; j < 2u; ++j) {
            uint8_t t = (uint8_t)(mem(fr, io, (uint16_t)(set + y)) << 2);
            R(ASCREEN_PPU_ADDRESS + 2u + x - 2u) = t;
            R(ASCREEN_PPU_ADDRESS + 2u + x - 1u) = (uint8_t)(t + 1u);
            R(ASCREEN_PPU_ADDRESS + 2u + x + 2u) = (uint8_t)(t + 2u);
            R(ASCREEN_PPU_ADDRESS + 2u + x + 3u) = (uint8_t)(t + 3u);
            x = (uint8_t)(x + 2u);
            ++y;
        }
        x = (uint8_t)(x + 4u);
    }
    {                                               /* _attributes_to_ppu_address */
        uint8_t a = R(Z04), p;
        carry = 0u;
        p = rol8(&a, &carry);
        (void)rol8(&a, &carry);  (void)rol8(&a, &carry);  (void)rol8(&a, &carry);
        R(0x08u) = (uint8_t)(a & 7u);
        R(ASCREEN_PPU_ADDRESS + 1u + x) = (uint8_t)((p & 0x38u) | R(0x08u) | 0xC0u);
        R(ASCREEN_PPU_ADDRESS + x) = R(0x09u);
        x = (uint8_t)(x + 2u);
    }
    R(ASCREEN_PPU_ADDRESS + x) = mem(fr, io, (uint16_t)(BS_TSA_ATTRIBUTES + id));
    R(Z0D) = (uint8_t)(x + 1u);
    bankswitch(fr, 5u);
}

/* _objects_scrolling_left_common: z0C steps leftwards from (z05, z04),
 * a block every 4 (in the ending's second half, only the top half's). */
static void objects_scrolling_left_common(Mm1Front *fr, const Mm1FrontIO *io)
{
    for (;;) {
        if (R(Z05) & 0x80u) { return; }
        if (R(Z05) < R(ZSCREEN_END_OF_LEFT)) { return; }
        if ((R(Z04) & 3u) == 0u && ((R(Z04) & 0x10u) == 0u || R(ZENDING_SCREEN_FLAG) == 0u)) {
            update_stage_screen(fr, io);
        }
        if (R(Z04) == 0u) { R(Z05)--; }
        R(Z04)--;
        if (--R(Z0C) == 0u) { return; }
    }
}

static void objects_scrolling_left(Mm1Front *fr, const Mm1FrontIO *io)
{
    R(ZOBJECTS_SCROLLING_FLAG) = 0x01u;
    R(ZSCREEN_UPDATE_FLAG) = 0u;
    R(Z0D) = 0u;
    R(Z05) = (uint8_t)(R(AOBJECT_SCREEN) - 1u);
    R(Z04) = R(AOBJECT_XCOORD);
    objects_scrolling_left_common(fr, io);
}

static void objects_scrolling_right(Mm1Front *fr, const Mm1FrontIO *io)
{
    R(ZOBJECTS_SCROLLING_FLAG) = 0x41u;
    R(ZSCREEN_UPDATE_FLAG) = 0u;
    R(Z0D) = 0u;
    R(Z05) = (uint8_t)(R(AOBJECT_SCREEN) + 1u);
    R(Z04) = R(AOBJECT_XCOORD);
    for (;;) {
        if (R(Z05) > R(ZSCREEN_END_OF_RIGHT)) { return; }
        if ((R(Z04) & 3u) == 0u) { update_stage_screen(fr, io); }
        if (++R(Z04) == 0u) { R(Z05)++; }
        if (--R(Z0C) == 0u) { return; }
    }
}

/* _draw_entire_screen: screen a's 64 blocks, 2 a step (NMI off: drawn at
 * once). */
static void draw_entire_screen(Mm1Front *fr, const Mm1FrontIO *io, uint8_t a)
{
    R(Z05) = a;
    R(Z04) = 0xFFu;
    R(ZOBJECT_RAM_INDEX) = 0u;
    do {
        R(Z0D) = 0u;
        R(ZSCREEN_UPDATE_FLAG) = 0u;
        R(Z0C) = 8u;
        objects_scrolling_left_common(fr, io);
        if (R(ZPPU_CTRL) & 0x80u) { nmi_wait(fr, io); }
        else { screen_update(fr, io); }
    } while (R(Z04) != 0xFFu);
}

/* _objects_leftward for Mega Man (slot 0): his x less his speed, held at
 * the left end.  (His wall check against the map is not run: the ending's
 * path has none.) */
static void megaman_leftward(Mm1Front *fr)
{
    unsigned v = (unsigned)R(AOBJECT_XCOORD_FRAC) - R(AOBJECT_XSPEED_FRAC);
    unsigned b = (v >> 8) & 1u, w;
    uint8_t x, sc;
    R(ZOBJ_IN_PROCESS_XSPEED) = (uint8_t)v;
    w = (unsigned)R(AOBJECT_XCOORD) - R(AOBJECT_XSPEED) - b;
    x = (uint8_t)w;
    sc = (uint8_t)(R(AOBJECT_SCREEN) - ((w >> 8) & 1u));
    if ((int8_t)(sc - R(ZSCREEN_END_OF_LEFT)) < 0 || (sc == R(ZSCREEN_END_OF_LEFT) && x < 0x10u)) {
        sc = R(ZSCREEN_END_OF_LEFT);
        x = 0x10u;
        R(ZSCROLL_END_DIRECTION) = 0x04u;
    }
    R(ZOBJ_IN_PROCESS_SCREEN) = sc;
    R(ZOBJ_IN_PROCESS_X) = x;
}

/* _objects_screen_moving: the camera on Mega Man ($80 behind), held to the
 * section's ends; the columns scrolled in drawn. */
static void objects_screen_moving(Mm1Front *fr, const Mm1FrontIO *io)
{
    unsigned v = (unsigned)R(ZOBJ_IN_PROCESS_X) - 0x80u;
    uint8_t sc = (uint8_t)(R(ZOBJ_IN_PROCESS_SCREEN) - ((v >> 8) & 1u));
    R(ZSCREEN_XCOORD) = (uint8_t)v;
    if ((int8_t)(sc - R(ZSCREEN_END_OF_LEFT)) < 0) {
        R(ZSCREEN) = R(ZSCREEN_END_OF_LEFT);
        R(ZSCREEN_XCOORD) = 0u;
    } else if (sc == R(ZSCREEN_END_OF_RIGHT)) {
        R(ZSCREEN) = sc;
        R(ZSCREEN_XCOORD) = 0u;
    } else {
        unsigned d = (unsigned)R(AOBJECT_XCOORD) - R(ZOBJ_IN_PROCESS_X);
        uint8_t hi = (uint8_t)(R(AOBJECT_SCREEN) - R(ZOBJ_IN_PROCESS_SCREEN) - ((d >> 8) & 1u));
        R(ZSCREEN) = sc;
        R(Z0C) = (uint8_t)d;
        if (hi & 0x80u) {
            R(Z0C) = (uint8_t)(0u - R(Z0C));
            if (R(Z0C) != 0u) { objects_scrolling_right(fr, io); }
        } else if (R(Z0C) != 0u) {
            objects_scrolling_left(fr, io);
        }
    }
    {
        uint8_t k = R(ZOBJECT_RAM_INDEX);
        R(AOBJECT_SCREEN + k) = R(ZOBJ_IN_PROCESS_SCREEN);
        R(AOBJECT_XCOORD + k) = R(ZOBJ_IN_PROCESS_X);
        R(AOBJECT_XCOORD_FRAC + k) = R(ZOBJ_IN_PROCESS_XSPEED);
    }
}

/* _draw_score_bar_tile */
static void score_bar_tile(Mm1Front *fr, uint8_t *yo)
{
    uint8_t y = *yo;
    R(AOAM_X + y) = R(Z0C);
    R(AOAM_TILES + y) = R(Z0F);
    R(AOAM_ATTRIBUTES + y) = R(Z12);
    R(AOAM_Y + y) = R(Z0E);
    if (y == 0xF8u) { return; }
    *yo = (uint8_t)(y + 4u);
    if (R(Z0E) == 0xF8u) { return; }
    R(Z0E) = (uint8_t)(R(Z0E) - 8u);
}

/* _calc_vertical_bar: a 7-tile bar of v units (4 a tile). */
static void calc_vertical_bar(Mm1Front *fr, uint8_t *yo, uint8_t v)
{
    uint8_t n = (uint8_t)(v >> 2), x;
    R(Z11) = (uint8_t)(R(Z05) - (v & 3u));
    for (x = 0u; x < 7u; ++x) {
        uint8_t t;
        if (x < n) { t = R(Z04); }
        else if (x == n && R(Z11) != 0u) { t = R(Z11); }
        else { t = R(Z05); }
        R(Z0F) = t;
        score_bar_tile(fr, yo);
    }
}

/* _draw_score_bar: the score, HP and weapon bars (from OAM offset z0D). */
static void draw_score_bar(Mm1Front *fr)
{
    uint8_t y = R(Z0D);
    int k;
    if (R(ZSTAGE_CLEAR_FLAG) & 0x80u) { R(Z0D) = y; return; }
    R(Z0C) = 0x68u;
    R(Z12) = 0x01u;
    for (k = 6; k >= 0; --k) {
        R(Z0E) = 0x10u;
        R(Z0F) = (uint8_t)(R(M1R_SCORE + (unsigned)k) | 0xF0u);
        score_bar_tile(fr, &y);
        R(Z0C) = (uint8_t)(R(Z0C) + 8u);
    }
    if (R(ZSTAGE_CLEAR_FLAG) == 0u) {
        R(Z05) = 0xFEu;  R(Z04) = 0xFAu;
        R(Z12) = 0x01u;  R(Z0C) = 0x18u;  R(Z0E) = 0x48u;
        calc_vertical_bar(fr, &y, R(ZMEGAMAN_HP));
        R(Z12) = 0x00u;  R(Z0C) = 0x10u;
        R(Z0E) = (R(0x5Fu) != 0u) ? 0x48u : 0xF8u;   /* zcurrent_weapon */
        R(Z05) = 0xDFu;  R(Z04) = 0xDBu;
        calc_vertical_bar(fr, &y, R((uint8_t)(ZMEGAMAN_HP + R(0x5Fu))));
        if (R(ZBOSS_AI_POINTER) != 0u) {
            R(Z12) = 0x02u;  R(Z0C) = 0x28u;  R(Z0E) = 0x48u;
            calc_vertical_bar(fr, &y, R(0x6C1u));
        }
    }
    R(Z0D) = y;
}

/* _sprites: every object (alternate frames in opposite orders) and the
 * score bar. */
static void sprites(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint8_t n = R(ZSPRITES_POINTER);
    int k;
    R(Z0D) = 0u;
    init_sprites(fr, 0u, 0x40u);
    if (R(ZNMI_FRAME) & 1u) {
        draw_score_bar(fr);
        for (k = 0; k < (int)n; ++k) { if (!draw_object(fr, io, (uint8_t)k)) { return; } }
    } else {
        for (k = (int)n - 1; k >= 0; --k) { if (!draw_object(fr, io, (uint8_t)k)) { return; } }
        draw_score_bar(fr);
    }
}

/* _generate_object_common into slot x, from zobject_ram_index's slot. */
static void generate_object_common(Mm1Front *fr, uint8_t x, uint8_t id)
{
    uint8_t s = R(ZOBJECT_RAM_INDEX);
    R(AOBJECT_ID + x) = id;
    R(AOBJECT_POINTER + x) = 0xFFu;
    R(AOBJECT_YCOORD + x) = R(AOBJECT_YCOORD + s);
    R(AOBJECT_XCOORD + x) = R(AOBJECT_XCOORD + s);
    R(AOBJECT_SCREEN + x) = R(AOBJECT_SCREEN + s);
    R(AOBJECT_FLAG + x) = (uint8_t)((R(AOBJECT_FLAG + s) & OBJECTS_RIGHT) | 0x01u);
    R(0x6C0u + x) = 0x14u;
    R(AOBJECT_FRAMESET_T + x) = 0u;
    R(AOBJECT_TIMER + x) = 0u;
    R(AOBJECT_FROZEN_T + x) = 0u;
}

/* _ending_objects_no_xcoord_move: a frame (and the ending's slow clock). */
static void ending_frame(Mm1Front *fr, const Mm1FrontIO *io)
{
    sprites(fr, io);
    nmi_wait(fr, io);
    if (++R(ZENDING_FRAME) == 0x3Eu) {
        R(ZENDING_TIMER)++;
        R(ZENDING_FRAME) = 0u;
    }
    bankswitch(fr, 6u);
}

/* _ending_objects_xcoord_move: Mega Man walks left, the camera follows. */
static void ending_walk(Mm1Front *fr, const Mm1FrontIO *io)
{
    bankswitch(fr, 5u);
    megaman_leftward(fr);
    objects_screen_moving(fr, io);
    ending_frame(fr, io);
}

/* _spawn_tiles: 16 bytes a frame of spawn_tiles_table's entry (z01). */
static void spawn_tiles(Mm1Front *fr, const Mm1FrontIO *io, uint8_t z01)
{
    uint8_t x, a, b;
    uint16_t src;
    int y;
    if (R(ZSPAWN_TILES_SIZE) == 0u) {
        R(ZSPAWN_TILES_INDEX) = z01;
        R(ZSPAWN_TILES_SIZE) = 0x10u;
    }
    R(ZSPAWN_TILES_SIZE)--;
    x = R(ZSPAWN_TILES_INDEX);
    R(AOBJECT_PPU_ADDRESS) = rom(io, 7u, (uint16_t)(B7_SPAWN_TILES + x));
    a = rom(io, 7u, (uint16_t)(B7_SPAWN_TILES + x + 1u));
    b = (uint8_t)(a & 3u);                             /* _tiles_address */
    src = (uint16_t)(((((a & 0xFCu) >> 2) | 0x80u) << 8) | (uint8_t)(R(ZSPAWN_TILES_SIZE) << 4));
    R(AOBJECT_PPU_ADDRESS + 1u) = (uint8_t)(R(ZSPAWN_TILES_SIZE) << 4);
    for (y = 15; y >= 0; --y) { R(AOBJECT_PPU_DATA + (unsigned)y) = rom(io, b, (uint16_t)(src + (unsigned)y)); }
    R(ZOBJ_TILES_SIZE) = 0x10u;
}

/* The ending's @print_string: the next string's count, PPU address and
 * letters to the object tile upload. */
static void ending_print_string(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint16_t p = (uint16_t)(R(ZENDING_POINTER) | (R(ZENDING_POINTER + 1u) << 8));
    uint8_t y = R(ZTILES_ADDRESS), n;
    int x;
    n = rom(io, 6u, (uint16_t)(p + y));
    R(ZOBJ_TILES_SIZE) = n;
    for (x = -1;;) {
        if (++y == 0u) { R(ZENDING_POINTER + 1u)++; p = (uint16_t)(p + 0x100u); }
        if (++x == (int)n + 2) { break; }
        R(AOBJECT_PPU_ADDRESS + (unsigned)x) = rom(io, 6u, (uint16_t)(p + y));
    }
    R(ZTILES_ADDRESS) = y;
}

/* @print_next_string_on_middle */
static void ending_print_on_middle(Mm1Front *fr, const Mm1FrontIO *io, uint8_t a)
{
    uint16_t p;
    uint8_t y;
    R(ZTIMER) = (uint8_t)(R(ZTIMER) - 2u);
    if (a == 0xFCu) { R(ZTIMER) = 0xFEu; }
    p = (uint16_t)(R(ZENDING_POINTER) | (R(ZENDING_POINTER + 1u) << 8));
    y = R(ZTILES_ADDRESS);
    if (rom(io, 6u, (uint16_t)(p + y)) != 0xFFu) { ending_print_string(fr, io); return; }
    if (++y == 0u) { R(ZENDING_POINTER + 1u)++; }
    R(ZTILES_ADDRESS) = y;
}

/* _stage_start .. _init_regular for stage 11 (the ending's map). */
static void ending_stage_start(Mm1Front *fr, const Mm1FrontIO *io)
{
    uint8_t x, left, k;
    R(0xAEu) = 0u;                                   /* zscore_ball */
    R(0xABu) = 0u;                                   /* zcheckpoint_pointer */
    tiles_init(fr, io);
    init_stage_palette(fr, io);
    x = R(M1R_CURRENT_STAGE);                        /* + checkpoint 0 */
    left = rom(io, 7u, (uint16_t)(B7_CKPT0_RESPAWN_ROOM + x));
    R(ZSCREEN_END_OF_LEFT) = left;
    R(ZSCREEN) = (uint8_t)(left + 1u);
    draw_entire_screen(fr, io, (uint8_t)(left + 1u));
    R(AOBJECT_SCREEN) = left;
    draw_entire_screen(fr, io, left);
    R(ZENDING_OBJPAL_INDEX) = rom(io, 5u, (uint16_t)(B5_ENEMIES_INDEX + x));
    R(ZENEMIES_INDEX) = (uint8_t)(R(ZENDING_OBJPAL_INDEX) + 1u);
    R(ZSCROLL_DIRECTION_INDEX) = rom(io, 5u, (uint16_t)(B5_SCROLL_DIR_INDEX + x));
    {   /* _scrolling_set */
        uint8_t yi = R(ZSCROLL_DIRECTION_INDEX), a;
        bankswitch_stage(fr);
        a = (yi & 0x80u) ? 0u : mem(fr, io, (uint16_t)(BS_SCROLL_SET + yi));
        bankswitch(fr, 5u);
        R(ZSCREEN_END_OF_RIGHT) = (uint8_t)((a & 0x1Fu) + left);
    }
    R(ZSCREEN) = R(AOBJECT_SCREEN);
    R(ZSCREEN_XCOORD) = 0u;
    R(0x5Fu) = 0u;                                   /* zcurrent_weapon */
    R(ZBOSS_AI_POINTER) = 0u;
    R(0x6C1u) = 0u;
    for (k = 0u; k < 16u; ++k) { R(0x7Bu + k) = 0u;  R(0x5A0u + k) = 0u;  R(0x5B0u + k) = 0u; }
    init_sprites(fr, 0u, 0x40u);
    R(ZSPRITES_POINTER) = 0x20u;
    for (k = 0u; k < 0x20u; ++k) { R(AOBJECT_YCOORD + 1u + k) = 0xF8u; }   /* _init_enemies_special_blockset */
    for (k = 0u; k < 16u; ++k) { R(0x7Bu + k) = 0xFFu; }
    track_queue(fr, rom(io, 5u, (uint16_t)(B5_TRACKS + x)));
    R(AOBJECT_XCOORD) = 0x80u;
    R(ZOBJ_IN_PROCESS_X) = 0x80u;
    R(AOBJECT_YCOORD) = 0x04u;
    R(ZPPU_CTRL) |= 0x80u;
    R(ZNMI_WAIT) = R(ZPPU_CTRL);
}

void mm1_front_ending(Mm1Front *fr, const Mm1FrontIO *io)
{
    static const uint8_t k_string_palettes[4] = { 0x21u, 0x11u, 0x01u, 0x0Fu };   /* white/light/dark azure, black */
    uint8_t x, t;
    if (fr == NULL || io == NULL) { return; }
    /* _stage_clear's end for Wily 4 (_ending_to_stage_select_jmp @is_wily4:
     * zstage_clear_flag decremented twice, to $FF -- no score or HP bar in
     * the ending): on to stage 11 */
    R(ZSTAGE_CLEAR_FLAG) = 0xFFu;
    R(M1R_CURRENT_STAGE) = STAGE_ENDING;
    R(ZPPU_CTRL) = 0x10u;
    R(ZPPU_MASK) = 0x06u;
    R(ZSCREEN_UPDATE_FLAG) = 0u;
    R(ZOBJ_TILES_SIZE) = 0u;
    R(ZPAL_FLAG) = 0u;
    ending_stage_start(fr, io);
    bankswitch(fr, 6u);                              /* _jump_to_ending */

    /* _ending */
    R(AOBJECT_YCOORD) = 0xF8u;
    R(AOBJECT_FROZEN_T) = 0u;
    R(ZENDING_FRAME) = 0u;
    R(ZENDING_TIMER) = 0u;
    R(ZENDING_OBJPAL_INDEX) = 0u;
    R(ZSCREEN_END_OF_LEFT) = 0x14u;
    R(ZSCREEN_END_OF_RIGHT) = 0x1Eu;
    R(Z0C) = 0x30u;
    for (x = 4u; x >= 1u; --x) {                     /* @loop_black_edge */
        generate_object_common(fr, x, R(Z0C));
        R(AOBJECT_POINTER + x) = 0x8Bu;
        R(AOBJECT_FLAG + x) = 0u;
        R(AOBJECT_YCOORD + x) = 0x77u;
        R(AOBJECT_XCOORD + x) = R(Z0C);
        R(Z0C) = (uint8_t)(R(Z0C) + 0x40u);
    }
    do { ending_frame(fr, io); } while (R(ZENDING_TIMER) != 1u);    /* @string_hidden_loop */
    R(ZTIMER) = 3u;
    R(ZENDING_TIMER) = 0u;
    R(ZTILES_ADDRESS) = 0u;
    R(ZENDING_POINTER) = (uint8_t)B6_ENDING_STRINGS;
    R(ZENDING_POINTER + 1u) = (uint8_t)(B6_ENDING_STRINGS >> 8);
    for (;;) {                                       /* @string_mainloop: 3 pages */
        uint16_t p = (uint16_t)(R(ZENDING_POINTER) | (R(ZENDING_POINTER + 1u) << 8));
        uint8_t y = R(ZTILES_ADDRESS);
        int lines;
        R(ZENDING_LINES) = rom(io, 6u, (uint16_t)(p + y));
        if (++y == 0u) { R(ZENDING_POINTER + 1u)++; }
        R(ZTILES_ADDRESS) = y;
        do {                                         /* @print_string_loop */
            ending_print_string(fr, io);
            ending_frame(fr, io);
        } while (--R(ZENDING_LINES) != 0u);
        lines = 2;                                   /* @string_palettes_loop: fade in */
        for (;;) {
            if ((R(ZNMI_FRAME) & 7u) == 0u) {
                R(ABG_PAL_ORIGINAL + 1u) = k_string_palettes[lines];
                update_background_palette(fr, 0);
                if (--lines < 0) { break; }
            }
            ending_frame(fr, io);
        }
        do { ending_frame(fr, io); } while (R(ZENDING_TIMER) != 8u);  /* @print_all_strings */
        R(ZENDING_TIMER) = 0u;
        R(ZENDING_FRAME) = 0u;
        lines = 0;                                   /* @disappear_all_strings */
        for (;;) {
            if ((R(ZNMI_FRAME) & 7u) == 0u) {
                ++lines;
                R(ABG_PAL_ORIGINAL + 1u) = k_string_palettes[lines];
                update_background_palette(fr, 0);
                if (lines == 3) { break; }
            }
            ending_frame(fr, io);
        }
        R(ZENDING_LINES) = 5u;                       /* @clear_string_mainloop */
        R(AOBJECT_PPU_ADDRESS) = 0x22u;
        R(AOBJECT_PPU_ADDRESS + 1u) = 0x42u;
        do {
            unsigned v;
            R(ZOBJ_TILES_SIZE) = 0x1Cu;
            for (x = 0x1Cu; x >= 1u; --x) { R(AOBJECT_PPU_ADDRESS + 1u + x) = 0x04u; }
            ending_frame(fr, io);
            v = (unsigned)R(AOBJECT_PPU_ADDRESS + 1u) + 0x40u;
            R(AOBJECT_PPU_ADDRESS + 1u) = (uint8_t)v;
            R(AOBJECT_PPU_ADDRESS) = (uint8_t)(R(AOBJECT_PPU_ADDRESS) + (v >> 8));
        } while (--R(ZENDING_LINES) != 0u);
        if (--R(ZTIMER) == 0u) { break; }
    }
    {   /* Mega Man beams down (_got_megaman_ending_landing_ycoord) */
        uint8_t ta = R(ZTILES_ADDRESS);
        R(AOBJECT_YCOORD) = 0x04u;
        R(AOBJECT_POINTER) = 0x14u;
        R(AOBJECT_FLAG) = (uint8_t)(0x04u | OBJECTS_RIGHT);   /* can_collide_map | objects_right */
        R(ZTILES_ADDRESS) = rom(io, 7u, (uint16_t)(B7_CKPT0_YCOORD + R(M1R_CURRENT_STAGE) + R(0xABu)));
        do {
            R(AOBJECT_FRAMESET_T) = 0u;
            R(AOBJECT_YCOORD) = (uint8_t)(R(AOBJECT_YCOORD) + 0x10u);
            sprites(fr, io);
            nmi_wait(fr, io);
        } while (R(AOBJECT_YCOORD) != R(ZTILES_ADDRESS));
        R(AOBJECT_YSPEED) = 0u;
        bankswitch(fr, 6u);
        R(ZTILES_ADDRESS) = ta;
    }
    R(ZENDING_SCREEN_FLAG)++;
    do { ending_frame(fr, io); } while (R(AOBJECT_FRAMESET_T) != 0u);  /* @teleport */
    R(AOBJECT_FLAG) = 0u;
    R(AOBJECT_POINTER) = 0x06u;
    R(ABG_PAL_ORIGINAL + 1u) = 0x21u;
    update_background_palette(fr, 0);
    R(ZTIMER) = 0xFEu;

    for (;;) {                                       /* @ending_mainloop */
        unsigned c = 0u;
        for (x = 4u; x >= 1u; --x) {                 /* the black edges drift */
            unsigned v = (unsigned)R(AOBJECT_XCOORD_FRAC + x) + 0xB0u + c;
            R(AOBJECT_XCOORD_FRAC + x) = (uint8_t)v;
            v = (unsigned)R(AOBJECT_XCOORD + x) + (v >> 8);
            R(AOBJECT_XCOORD + x) = (uint8_t)v;
            c = (v >> 8) & 1u;
        }
        if (R(AOBJECT_YCOORD + 5u) != 0xF8u) {       /* @sunset_move */
            for (x = 5u; x < 8u; ++x) {
                unsigned v;
                if (R(AOBJECT_YCOORD + x) == 0xF8u) { continue; }
                v = (unsigned)R(AOBJECT_XCOORD_FRAC + x) - 0xB0u;
                R(AOBJECT_XCOORD_FRAC + x) = (uint8_t)v;
                R(AOBJECT_XCOORD + x) = (uint8_t)(R(AOBJECT_XCOORD + x) - ((v >> 8) & 1u));
                v = (unsigned)R(AOBJECT_YCOORD_FRAC + x) + 0x0Eu;
                R(AOBJECT_YCOORD_FRAC + x) = (uint8_t)v;
                R(AOBJECT_YCOORD + x) = (uint8_t)(R(AOBJECT_YCOORD + x) + (v >> 8));
                if (R(AOBJECT_YCOORD + x) >= 0x58u) { R(AOBJECT_YCOORD + x) = 0xF8u; }
            }
        }
        {   /* @objects_move_common: the next palette/objects event, by screen */
            uint8_t i = R(ZENDING_OBJPAL_INDEX), e = rom(io, 6u, (uint16_t)(B6_ENDING_SET + i));
            unsigned v = (unsigned)R(ZSCREEN_XCOORD) - (e & 0xF0u);
            uint8_t hi = (uint8_t)(R(ZSCREEN) - ((e & 0x0Fu) | 0x10u) - ((v >> 8) & 1u));
            int borrow = ((int)R(ZSCREEN) - (int)((e & 0x0Fu) | 0x10u) - (int)((v >> 8) & 1u)) < 0;
            R(Z0C) = (uint8_t)v;
            if (borrow || (hi == 0u && R(Z0C) == 0u)) {           /* @arrived */
                uint8_t a = rom(io, 6u, (uint16_t)(B6_ENDING_SET + ++i));
                if (a < 0xFCu) {                                  /* @set_palettes */
                    uint8_t n = a, yv = rom(io, 6u, (uint16_t)(B6_ENDING_SET + ++i));
                    ++i;
                    while (n-- != 0u) { R(ABG_PAL_ORIGINAL + yv) = rom(io, 6u, (uint16_t)(B6_ENDING_SET + i)); ++i; ++yv; }
                    R(AOBJECT_PALETTE) = rom(io, 6u, (uint16_t)(B6_ENDING_SET + i));
                    ++i;
                    R(ZENDING_OBJPAL_INDEX) = i;
                    update_background_palette(fr, 0);
                    R(ZPAL_TYPE) = 0x20u;
                } else {                                          /* @set_objects */
                    R(ZENDING_OBJPAL_INDEX) = (uint8_t)(i + 1u);
                    if (a == 0xFEu || a == 0xFDu) {               /* Roll, Dr. Light */
                        uint8_t sl = (a == 0xFEu) ? 0x10u : 0x11u;
                        R(AOBJECT_POINTER + sl) = (a == 0xFEu) ? 0x8Fu : 0x90u;
                        R(AOBJECT_XCOORD + sl) = R(ZSCREEN_XCOORD);
                        R(AOBJECT_YCOORD + sl) = 0x64u;
                        R(AOBJECT_FLAG + sl) = OBJECTS_RIGHT;
                        R(AOBJECT_FRAMESET_T + sl) = 0u;
                        R(AOBJECT_TIMER + sl) = 0u;
                        R(AOBJECT_FROZEN_T + sl) = 0u;
                    } else if (a == 0xFFu) {                      /* @sunset */
                        uint8_t yy = 0x10u, id = 0x8Cu;
                        for (x = 5u; x < 8u; ++x, ++id) {
                            R(AOBJECT_POINTER + x) = id;
                            R(AOBJECT_XCOORD + x) = 0x80u;
                            R(AOBJECT_YCOORD + x) = yy;
                            yy = (uint8_t)(yy + 0x10u);
                            R(AOBJECT_FLAG + x) = 0u;
                            R(AOBJECT_YCOORD_FRAC + x) = 0u;
                            R(AOBJECT_XCOORD_FRAC + x) = 0u;
                        }
                    } else {                                      /* $FC: tiles to stream */
                        R(ZSPAWN_TILES_INDEX) = 0x0Eu;
                        R(ZENDING_SPAWN_TILES) = 3u;
                    }
                }
            }
        }
        if (R(ZENDING_SPAWN_TILES) != 0u) {          /* @check_spawn */
            spawn_tiles(fr, io, R(ZSPAWN_TILES_INDEX));
            if (R(ZSPAWN_TILES_SIZE) == 0u) {
                R(ZSPAWN_TILES_INDEX) = (uint8_t)(R(ZSPAWN_TILES_INDEX) + 2u);
                R(ZENDING_SPAWN_TILES)--;
            }
        }
        R(ZOBJECT_RAM_INDEX) = 0u;
        R(AOBJECT_XSPEED) = 0u;
        R(AOBJECT_XSPEED_FRAC) = 0xB0u;
        ending_walk(fr, io);
        t = R(ZSCREEN_XCOORD);
        if (t != 0u) {
            if (t == R(ZTIMER)) { ending_print_on_middle(fr, io, t); }
            continue;
        }
        if (R(ZSCREEN) == 0x14u) { break; }          /* @on_middle, home */
    }

    /* @is_14: Mega Man jumps */
    R(AOBJECT_POINTER) = 0x91u;
    R(AOBJECT_YSPEED) = 0x04u;
    R(AOBJECT_YSPEED_FRAC) = 0xDFu;
    R(AOBJECT_FRAMESET_T) = 0u;
    for (;;) {
        unsigned v = (unsigned)R(AOBJECT_YCOORD_FRAC) - R(AOBJECT_YSPEED_FRAC);
        R(AOBJECT_YCOORD_FRAC) = (uint8_t)v;
        R(AOBJECT_YCOORD) = (uint8_t)(R(AOBJECT_YCOORD) - R(AOBJECT_YSPEED) - ((v >> 8) & 1u));
        v = (unsigned)R(AOBJECT_YSPEED_FRAC) - 0x40u;
        R(AOBJECT_YSPEED_FRAC) = (uint8_t)v;
        R(AOBJECT_YSPEED) = (uint8_t)(R(AOBJECT_YSPEED) - ((v >> 8) & 1u));
        if (R(AOBJECT_YSPEED) & 0x80u) { break; }
        ending_frame(fr, io);
    }
    R(AOBJECT_FROZEN_T + 17u)++;
    R(ZTILES_ADDRESS) = 2u;                          /* the last two lines, a letter each 8 frames */
    {
        uint8_t xi = 0u;
        do {
            R(ZENDING_POINTER + 1u) = rom(io, 6u, (uint16_t)(B6_ENDING_STRING_21 + xi++));
            R(AOBJECT_PPU_ADDRESS) = rom(io, 6u, (uint16_t)(B6_ENDING_STRING_21 + xi++));
            R(AOBJECT_PPU_ADDRESS + 1u) = rom(io, 6u, (uint16_t)(B6_ENDING_STRING_21 + xi++));
            do {
                R(AOBJECT_PPU_DATA) = rom(io, 6u, (uint16_t)(B6_ENDING_STRING_21 + xi++));
                R(ZOBJ_TILES_SIZE)++;
                R(ZENDING_POINTER) = xi;
                do { ending_frame(fr, io); } while ((R(ZNMI_FRAME) & 7u) != 0u);
                R(AOBJECT_PPU_ADDRESS + 1u)++;
                xi = R(ZENDING_POINTER);
            } while (--R(ZENDING_POINTER + 1u) != 0u);
        } while (--R(ZTILES_ADDRESS) != 0u);
    }
    do { ending_frame(fr, io); } while ((R(ZJOY1_PRESSED) & START_BUTTON) == 0u);   /* @not_pressed */
    R(ZENDING_SCREEN_FLAG) = 0u;
    R(ZSTAGE_CLEAR_FLAG) = 1u;
    /* _ending_to_stage_select -> _ending_to_stage_select_jmp: stage 0's flag
     * (Cut Man's, again), then the stage select */
    R(M1R_CURRENT_STAGE) = 0u;
    nmi_disable(fr);
    R(ZSTAGE_CLEAR_FLAG)--;
    R(M1R_GOT_WEAPON) = (uint8_t)(R(M1R_GOT_WEAPON) | rom(io, 7u, 0xC148u));
    R(M1R_STAGE_SELECT) = 0u;
    R(0x55u) = 0u;                                   /* zmegaman_invincibility_time */
    R(0x68u) = 0u;
    bankswitch(fr, 5u);
}

/* For the Mega Game select (M9): the picked stage's show (0-5, or 6 for Dr.
 * Wily's), on the screen MM1's select would leave it: the select CHR, both
 * nametables cleared with the show's band ($27D0), the select's palettes. */
void mm1_front_boss_show(Mm1Front *fr, const Mm1FrontIO *io, uint8_t stage)
{
    unsigned c, i;
    if (fr == NULL || io == NULL) { return; }
    init_stage_select(fr, io);
    ppu_at(io, 0x20u, 0x00u);
    for (c = 0u; c < 2u; ++c) {
        for (i = 0u; i < 15u * 64u; ++i) { io->ppu_write(io->user, 0x20u); }
        for (i = 0u; i < 64u; ++i) { io->ppu_write(io->user, 0x00u); }
    }
    ppu_at(io, 0x27u, 0xD0u);
    for (i = 0u; i < 8u; ++i) { io->ppu_write(io->user, 0x50u); }
    for (i = 0u; i < 8u; ++i) { io->ppu_write(io->user, 0x55u); }
    for (i = 0u; i < 8u; ++i) { io->ppu_write(io->user, 0x05u); }
    R(ZPAL_ADDRESS) = (uint8_t)B6_SS_REGULAR_PALETTES;
    R(ZPAL_ADDRESS + 1u) = (uint8_t)(B6_SS_REGULAR_PALETTES >> 8);
    palette_update_do(fr, io, 0x20u);
    init_sprites(fr, 0u, 0x40u);
    R(ZSCREEN) = 0u;
    R(ZSCREEN_XCOORD) = 0u;
    R(ZSCREEN_YCOORD) = 0u;
    R(ZSCREEN_UPDATE_FLAG) = 0u;
    R(ZOBJ_TILES_SIZE) = 0u;
    R(ZPAL_FLAG) = 0u;
    R(ZNMI_WAIT) = 1u;
    R(ZPPU_CTRL) = (uint8_t)(0x10u | 0x80u);
    R(ZPPU_MASK) = 0x06u;
    R(M1R_CURRENT_STAGE) = stage;
    ss_boss_show(fr, io);
    bankswitch(fr, 5u);
}

/* ── The Mega Game's closing card (M9; the words are the port's) ────────────
 * On MM1's title-screen tiles and palette (stage 10's), lettered with its
 * font (constants/charmap/upperbits.asm: A-Z at $81-$9A, 0-9 at $D0-$D9,
 * space $A0), all text in palette 2 as the title's lower lines. */
static uint8_t card_tile(char c)
{
    if (c >= 'A' && c <= 'Z') { return (uint8_t)(c + 0x40); }
    if (c >= '0' && c <= '9') { return (uint8_t)(0xD0 + (c - '0')); }
    switch (c) {
    case '.':  return 0x9Cu;
    case ',':  return 0x9Du;
    case '\'': return 0x9Eu;
    case '!':  return 0x9Fu;
    default:   return 0xA0u;
    }
}

void mm1_front_card(Mm1Front *fr, const Mm1FrontIO *io, const char *const *lines, unsigned n)
{
    uint8_t st;
    unsigned i, t = 0u;
    if (fr == NULL || io == NULL) { return; }
    st = R(M1R_CURRENT_STAGE);
    R(M1R_CURRENT_STAGE) = 0x0Au;
    tiles_init(fr, io);
    init_stage_palette(fr, io);
    ppu_at(io, 0x20u, 0x00u);
    for (i = 0u; i < 960u; ++i) { io->ppu_write(io->user, 0xA0u); }
    for (i = 0u; i < 64u; ++i) { io->ppu_write(io->user, 0xAAu); }
    for (i = 0u; i < n && i < 15u; ++i) {          /* (13 from row 4; 14 or 15 -- MM4's, MM5's lines -- higher) */
        const char *l = lines[i];
        unsigned len = 0u, col, k;
        uint16_t a;
        while (l[len] != '\0' && len < 30u) { ++len; }
        col = (32u - len) / 2u;
        a = (uint16_t)(0x2000u + ((n <= 13u ? 4u : n == 14u ? 2u : 1u) + 2u * i) * 32u + col);
        ppu_at(io, (uint8_t)(a >> 8), (uint8_t)a);
        for (k = 0u; k < len; ++k) { io->ppu_write(io->user, card_tile(l[k])); }
    }
    init_sprites(fr, 0u, 0x40u);
    R(ZSCREEN) = 0u;
    R(ZSCREEN_XCOORD) = 0u;
    R(ZSCREEN_YCOORD) = 0u;
    R(ZSCREEN_UPDATE_FLAG) = 0u;
    R(ZOBJ_TILES_SIZE) = 0u;
    R(ZPAL_FLAG) = 0u;
    R(ZNMI_WAIT) = 1u;
    R(ZPPU_CTRL) = (uint8_t)(0x10u | 0x80u);
    R(ZPPU_MASK) = 0x06u;
    do { nmi_wait(fr, io); ++t; }                    /* (a held button is not a press) */
    while (t < 90u || (R(ZJOY1_PRESSED_BITS) & START_BUTTON) == 0u);
    nmi_disable(fr);
    R(M1R_CURRENT_STAGE) = st;
    bankswitch(fr, 5u);
}
