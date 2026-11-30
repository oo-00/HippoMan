/* mm4_game.c -- Mega Man 4's main thread ($C50C), transcribed.  See
 * mm4_game.h. */
#include "core/mm4_game.h"

#include "core/mm4_after.h"
#include "core/mm4_ending.h"
#include "core/mm4_enemies.h"
#include "core/mm4_front.h"
#include "core/mm4_objects.h"
#include "core/mm4_physics.h"
#include "core/mm4_player.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define WR(a, v)  mm4_wr(m, (uint16_t)(a), (uint8_t)(v))

/* ---- the fixed bank's per-frame routines ($E0FA-$E571) ---------------------------------- */

/* $E1BF: block $0120,y's column $02 on screen (and drawn), for $E12E;
 * carry. */
static int block_on_screen(Mm4Machine *m, uint8_t y)
{
    unsigned r;
    int c;
    if (R(0x2B) & 0xC0u) { return 1; }
    R(0x00) = (uint8_t)(R(0xFC) >> 3);
    c = R(0x02) >= R(0x00);                            /* the SBC's carry, kept */
    R(0x01) = (uint8_t)(R(0x0120u + y) & 0x3Fu);
    r = (unsigned)R(0x01) - R(0xF9) - (c ? 0u : 1u);
    if (r > 0xFFu) { return 0; }
    if ((uint8_t)r == 0u) {                            /* $E1F8 */
        if (R(0x02) == R(0x00)) { return 0; }
        if (R(0x02) != R(0x24)) { return 1; }
        return R(0x01) == R(0x2A);
    }
    if ((uint8_t)r != 1u) { return 0; }
    if (R(0x02) == R(0x24)) { return R(0x01) == R(0x2A); }
    if (R(0x23) & 1u) { return 0; }
    ++R(0x02);
    return R(0x02) == R(0x24);
}

/* $E12E: block slot y ($0120: screen and flags, $0124/$0128 its
 * nametable address, $012C its tiles in the stage bank $A000-$A300):
 * its two columns queued ($0780,X), those on screen. */
static uint8_t block_draw(Mm4Machine *m, uint8_t y, uint8_t x)
{
    uint8_t t;
    R(0x0120u + y) &= 0xBFu;
    R(0x02) = (uint8_t)(R(0x0128u + y) & 0x1Fu);
    if (block_on_screen(m, y)) {
        R(0x0780u + x) = R(0x0124u + y);
        R(0x0784u + x) = R(0x0124u + y);
        R(0x0781u + x) = R(0x0128u + y);
        R(0x0785u + x) = (uint8_t)(R(0x0128u + y) | 0x20u);
        R(0x0782u + x) = 0u;
        R(0x0786u + x) = 0u;
        t = R(0x012Cu + y);
        R(0x0783u + x) = RD(0xA000u + t);
        R(0x0787u + x) = RD(0xA200u + t);
        R(0x11) = 0xFFu;
        x = (uint8_t)(x + 8u);
        y = R(0x10);
    }
    R(0x02) = (uint8_t)((R(0x0128u + y) & 0x1Fu) | 1u);   /* $E179 */
    if (!block_on_screen(m, y)) { return x; }
    R(0x0780u + x) = R(0x0124u + y);
    R(0x0784u + x) = R(0x0124u + y);
    R(0x0781u + x) = (uint8_t)(R(0x0128u + y) | 1u);
    R(0x0785u + x) = (uint8_t)(R(0x0128u + y) | 1u | 0x20u);
    R(0x0782u + x) = 0u;
    R(0x0786u + x) = 0u;
    t = R(0x012Cu + y);
    R(0x0783u + x) = RD(0xA100u + t);
    R(0x0787u + x) = RD(0xA300u + t);
    R(0x11) = 0xFFu;
    return (uint8_t)(x + 8u);
}

/* $E0FA: Ring Man's (stage 4) blocks that come and go ($0120-$012F, bits
 * 7 and 6: to draw) queued, the stage's bank at $A000. */
static void special_e0fa(Mm4Machine *m)
{
    uint8_t x;
    if (R(0x22) != 4u) { return; }
    R(0xF6) = 0x24u;
    mm4_bankswitch(m);
    if ((R(0x19) | R(0x1A)) != 0u) { return; }
    R(0x11) = 0u;
    x = 0u;
    R(0x10) = 3u;
    do {
        uint8_t y = R(0x10);
        if ((R(0x0120u + y) & 0xC0u) == 0xC0u) { x = block_draw(m, y, x); }
    } while (!(--R(0x10) & 0x80u));
    R(0x0780u + x) = R(0x11);
    R(0x19) = R(0x11);
}

/* $E262: a 32x32 block ($1D bit 7: pending; bits 0-5 the block, bit 6
 * the other nametable) redrawn through the NMI's queue. */
void mm4_draw_block(Mm4Machine *m)
{
    uint8_t y;
    if ((R(0x19) | R(0x1A)) != 0u || !(R(0x1D) & 0x80u)) { return; }
    R(0x1D) &= 0x7Fu;
    R(0x29) = (uint8_t)(R(0x1D) & 0x3Fu);
    y = 0u;
    if (R(0x1D) & 0x40u) {
        y = 4u;
        if (R(0x2B) & 0x20u) { y = 8u; }
    }
    mm4_draw_block_e286(m, y);
}

/* $E286 (mm4_ending.h): the block drawn, Y its nametable offset. */
void mm4_draw_block_e286(Mm4Machine *m, uint8_t y)
{
    uint8_t a;
    int x;
    R(0x10) = y;
    R(0x0781) = (uint8_t)((R(0x29) & 7u) << 2);
    {
        unsigned v = (unsigned)(R(0x29) & 0xF8u) << 4;        /* four ASL / ROL $0780 from 2 */
        R(0x0780) = (uint8_t)((2u << 4) | (v >> 8));
        a = (uint8_t)(v | R(0x0781));
    }
    R(0x0781) = a;
    R(0x0788) = (uint8_t)(a + 0x20u);
    R(0x078F) = (uint8_t)(a + 0x40u);
    R(0x0796) = (uint8_t)(a + 0x60u);
    R(0x079D) = (uint8_t)(R(0x29) | 0xC0u);
    a = (uint8_t)(R(0x0780) | R(0x10));
    R(0x0780) = a;
    R(0x0787) = a;
    R(0x078E) = a;
    R(0x0795) = a;
    R(0x079C) = (uint8_t)(a | 3u);
    R(0x0782) = 3u;
    R(0x0789) = 3u;
    R(0x0790) = 3u;
    R(0x0797) = 3u;
    R(0x079E) = 0u;
    mm4_screen_ptr(m, R(0x1C), 1);
    mm4_block_tiles(m);
    for (x = 3; x >= 0; --x) {
        R(0x0783u + (unsigned)x) = R(0x06C0u + (unsigned)x);
        R(0x078Au + (unsigned)x) = R(0x06C4u + (unsigned)x);
        R(0x0791u + (unsigned)x) = R(0x06C8u + (unsigned)x);
        R(0x0798u + (unsigned)x) = R(0x06CCu + (unsigned)x);
    }
    R(0x079F) = R(0x10);
    R(0x07A0) = 0xFFu;
    if ((R(0x29) & 0x3Fu) >= 0x38u) {
        for (x = 4; x >= 0; --x) { R(0x078Eu + (unsigned)x) = R(0x079Cu + (unsigned)x); }
    }
    R(0x19) = 0xFFu;                                   /* STX $19: X = $FF */
}

/* $E35C: a row of four blocks ($1B) redrawn, or ($1B = $40) the
 * attributes from $0680. */
static void special_e35c(Mm4Machine *m)
{
    if ((R(0x19) | R(0x1A)) != 0u) { return; }
    R(0x10) = 4u;
    if ((R(0x2B) & 0xC0u) == 0u) { R(0x10) = 8u; }
    R(0x10) |= 0x20u;
    if (R(0x1B) == 0u) { return; }
    if (R(0x1B) == 0x40u) {                            /* $E333 */
        int y;
        R(0x1B) = 0u;
        R(0x0780) = (uint8_t)(R(0x10) | 3u);
        R(0x0781) = 0xC0u;
        R(0x0782) = 0x3Fu;
        for (y = 0x3F; y >= 0; --y) {
            R(0x0783u + (unsigned)y) = R(0x0680u + (unsigned)y);
            R(0x0680u + (unsigned)y) = 0u;
        }
        R(0x07C3) = 0xFFu;
        R(0x19) = 0xFFu;
        return;
    }
    {                                                  /* $E37C: the row of four blocks from $1B */
        unsigned s;
        uint8_t a, x, y;
        R(0x1B) &= 0x7Fu;
        mm4_screen_ptr(m, R(0x1C), 1);
        a = R(0x1B);
        R(0x29) = a;
        R(0x0781) = (uint8_t)((a & 7u) << 2);
        {
            unsigned v = (unsigned)(a & 0xF8u) << 4;   /* four ASL / ROL $0780 from 2 */
            R(0x0780) = (uint8_t)((2u << 4) | (v >> 8));
            R(0x0781) = (uint8_t)(v | R(0x0781));
        }
        s = (unsigned)R(0x0781) + 0x20u;
        R(0x0794) = (uint8_t)s;
        s = (unsigned)R(0x0794) + 0x20u + (s >> 8);
        R(0x07A7) = (uint8_t)s;
        s = (unsigned)R(0x07A7) + 0x20u + (s >> 8);
        R(0x07BA) = (uint8_t)s;
        R(0x0780) |= R(0x10);
        R(0x0793) = R(0x0780);
        R(0x07A6) = R(0x0780);
        R(0x07B9) = R(0x0780);
        R(0x0782) = 0x0Fu;
        R(0x0795) = 0x0Fu;
        R(0x07A8) = 0x0Fu;
        R(0x07BB) = 0x0Fu;
        do {                                           /* $E3DE: a block */
            mm4_block_tiles(m);
            y = RD(0xE425u + (R(0x29) & 3u));
            x = 0u;
            do {
                do {
                    R(0x0780u + y) = R(0x06C0u + x);
                    ++y;
                    ++x;
                } while ((x & 3u) != 0u);
                y = (uint8_t)(y + 0x0Fu);
                R(0x0680u + R(0x29)) = R(0x10);
            } while (y < 0x4Cu);
            ++R(0x1B);
            ++R(0x29);
        } while ((R(0x29) & 3u) != 0u);
        R(0x07CC) = 0xFFu;
        if (R(0x29) >= 0x39u) { R(0x07A6) = 0xFFu; }
        R(0x19) = 0xFFu;
    }
}

/* $E35C for the ending (mm4_ending.h). */
void mm4_special_e35c(Mm4Machine *m)
{
    special_e35c(m);
}

/* $E429: the room's fade to dark ($0135 bit 7: back up), 5 frames a step. */
static void special_e429(Mm4Machine *m)
{
    int y;
    uint8_t a = R(0x0135);
    if (a == 0u) { return; }
    if (!(a & 0x80u)) {
        if (a & 0x40u) { return; }
        if (R(0x0136) == 0u) {
            for (y = 0x0F; y >= 0; --y) {
                uint8_t v = (uint8_t)(R(0x0620u + (unsigned)y) - R(0x0137));
                R(0x0600u + (unsigned)y) = (v & 0x80u) ? 0x0Fu : v;
            }
            R(0x18) = 0xFFu;
            R(0x0136) = 5u;
            R(0x0137) = (uint8_t)(R(0x0137) + 0x10u);
            if (R(0x0137) == 0x50u) { R(0x0135) = 0x40u; }
        }
        --R(0x0136);
        return;
    }
    if (R(0x0136) == 0u) {                             /* $E469 */
        unsigned s;
        for (y = 0x0F; y >= 0; --y) {
            uint8_t v = (uint8_t)(R(0x0620u + (unsigned)y) - R(0x0137));
            R(0x0600u + (unsigned)y) = (v & 0x80u) ? 0x0Fu : v;
        }
        R(0x18) = 0xFFu;
        R(0x0136) = 5u;
        s = (unsigned)R(0x0137) - 0x10u;
        R(0x0137) = (uint8_t)s;
        if (s > 0xFFu) { R(0x0135) = 0u; }
    }
    --R(0x0136);
}

/* $E49C: Drill's (stage 2: the lights on) attribute row $23E0 from $0660, the palette
 * 2 black, once ($1E). */
static void special_e49c(Mm4Machine *m)
{
    int y;
    if (R(0x1E) == 0u || R(0x22) != 2u || (R(0x19) | R(0x1A)) != 0u) { return; }
    R(0x0780) = 0x23u;
    R(0x0781) = 0xE0u;
    R(0x0782) = 0x1Fu;
    for (y = 0x1F; y >= 0; --y) { R(0x0783u + (unsigned)y) = R(0x0660u + (unsigned)y); }
    R(0x07A3) = 0xFFu;
    R(0x19) = 0xFFu;
    for (y = 3; y >= 0; --y) {
        R(0x0608u + (unsigned)y) = 0x0Fu;
        R(0x0628u + (unsigned)y) = 0x0Fu;
    }
    R(0x18) = 0xFFu;
    R(0x1E) = 0u;
}

/* $E4DD: a block broken ($0140-$0142): its bit set in $0680, its four
 * tiles blanked. */
static void special_e4dd(Mm4Machine *m)
{
    uint8_t x = R(0x0140), y, a;
    if (x == 0u) { return; }
    y = RD(0xE566u + x);
    for (;;) {
        a = RD(0xE577u + y);
        if (a & 0x80u) { return; }
        if (a == R(0x0141)) { break; }
        y = (uint8_t)(y + 2u);
    }
    if ((R(0x19) | R(0x1A)) != 0u) { return; }
    R(0x0140) = 0u;
    a = (uint8_t)(RD(0xE578u + y) | R(0x0142));
    R(0x0680u + (a >> 3)) |= RD(0xFCBFu + (a & 7u));
    a = R(0x0141);
    R(0x0781) = (uint8_t)((a & 7u) << 2);
    {
        unsigned v = (unsigned)(a & 0xF8u) << 4;       /* four ASL / ROL $0780 from 2 */
        R(0x0780) = (uint8_t)((2u << 4) | (v >> 8));
        R(0x0781) = (uint8_t)(v | R(0x0781));
    }
    R(0x0785) = R(0x0780);
    R(0x0781) |= RD(0xE5C4u + R(0x0142));
    R(0x0786) = (uint8_t)(R(0x0781) | 0x20u);
    R(0x0782) = 1u;
    R(0x0787) = 1u;
    R(0x0783) = 0u;
    R(0x0784) = 0u;
    R(0x0788) = 0u;
    R(0x0789) = 0u;
    R(0x078A) = 0xFFu;
    R(0x19) = 0xFFu;
}

/* ---- the stage -------------------------------------------------------------------------- */

/* $C846: $AC and $0100-$011F cleared. */
static void clear_0100(Mm4Machine *m)
{
    int y;
    R(0xAC) = 0u;
    for (y = 0x1F; y >= 0; --y) { R(0x0100u + (unsigned)y) = 0u; }
}

/* ---- the knob MM4_BOSS_ROOM (the Boss Gauntlet; tools/mm4_knobs.lua) ------------------ */

/* Each Robot Master's room as the ROM enters it through his door (measured
 * on fceux from the <stage>_boss_clean_nf tapes, the frame before his
 * music: tools/mm4_bossroomcheck.py --measure): the screen ($F9), the room
 * ($2B low nibble; $B530's flags $30: horizontal, a boss's), the CHR upload
 * set that holds his graphics (bank $28's $18-$1F: the pages of his room's
 * CHR stream $B560, as the stage start loads sets; Ring Man's: the
 * checkpoint's $49 for the room's tiles, then his $1C), the checkpoint's
 * palette ($48: his room keeps it, $B550 = 0), the stream's sprite
 * palettes ($0618-$061F), Mega Man's x as he walked in, and the door shut
 * behind him: the NT row its column (1) starts on, its tile, its two
 * attribute bytes' value. */
static const struct {
    uint8_t screen, room, chr, chr2, pal, x, spr[8], sh_row, sh_tile, sh_attr;
} k_boss_room[8] = {
    { 0x1Au, 0x08u, 0x18u, 0u, 2u, 0x21u, { 0x0F, 0x0F, 0x20, 0x26, 0x0F, 0x0F, 0x20, 0x29 }, 16u, 0x25u, 0x33u },   /* Bright */
    { 0x1Bu, 0x0Cu, 0x19u, 0u, 2u, 0x28u, { 0x0F, 0x0F, 0x38, 0x29, 0x0F, 0x0F, 0x27, 0x2C }, 12u, 0x91u, 0x99u },   /* Toad */
    { 0x16u, 0x09u, 0x1Au, 0u, 0u, 0x28u, { 0x0F, 0x0F, 0x20, 0x16, 0x0F, 0x0F, 0x20, 0x10 }, 16u, 0x5Fu, 0xCCu },   /* Drill */
    { 0x20u, 0x09u, 0x1Bu, 0u, 2u, 0x28u, { 0x0F, 0x0F, 0x20, 0x27, 0x0F, 0x20, 0x2C, 0x11 }, 16u, 0x22u, 0xBBu },   /* Pharaoh */
    { 0x18u, 0x0Cu, 0x49u, 0x1Cu, 6u, 0x28u, { 0x0F, 0x0F, 0x28, 0x16, 0x0F, 0x0F, 0x0F, 0x0F }, 16u, 0x1Fu, 0x88u }, /* Ring */
    { 0x17u, 0x08u, 0x1Du, 0u, 1u, 0x28u, { 0x0F, 0x0F, 0x20, 0x10, 0x0F, 0x0F, 0x20, 0x21 }, 16u, 0x03u, 0xCCu },   /* Dust */
    { 0x18u, 0x0Bu, 0x1Eu, 0u, 3u, 0x28u, { 0x0F, 0x0F, 0x20, 0x1C, 0x0F, 0x0F, 0x20, 0x16 }, 16u, 0xF9u, 0x88u },   /* Dive */
    { 0x1Au, 0x09u, 0x1Fu, 0u, 2u, 0x28u, { 0x0F, 0x0F, 0x20, 0x16, 0x0F, 0x0F, 0x20, 0x10 }, 16u, 0x11u, 0x88u },   /* Skull */
};

uint8_t mm4_boss_room_screen(uint8_t stage) { return stage < 8u ? k_boss_room[stage].screen : 0xFFu; }
uint8_t mm4_boss_room_room(uint8_t stage) { return stage < 8u ? k_boss_room[stage].room : 0xFFu; }

/* ---- the Boss Gauntlet's win flow (ga_flow.h; tools/mm4_knobs.lua's MM4_GA_*) ---------- */

/* With m->ga.on (off: every hook here returns at once), a Robot Master's
 * defeat (stage $22 0-7) goes as MM2's gauntlet: his own death runs (type
 * $77, $35AFD4: the slots cleared, his pieces, the music off), and as the
 * pieces leave the room (or 90 frames on, with slots $08-$17 free for the
 * drops) -- where the ROM's victory ($35B051: state $0B, its music, the
 * orbs, out) waits -- the tier's drops are the game's own
 * falling items (type $C6: $3BBC7A then $BC4A, as the Wily refights' $AFFA
 * drops one) and his slot the game's own teleporter (type $B3, $35A797,
 * animation $73), as $AFFA makes it; $B051's own check then finds the room
 * not clear and returns, every frame.  Touched, the teleporter puts Mega Man
 * in state $0F: there (at $C740, before his routine) $30 = 8 and its timer
 * ($0133) 1, so the frame ends the stage as a win does (mega_result WON). */

static const uint8_t k_ga_anim[4] = { 0x1Au, 0x1Bu, 0x1Cu, 0x1Du };   /* 0x76-0x79: $BC8C's big/small energy, weapon */

/* $35AFD4 (type $77's routine, his death; X his slot): the flow's BEATEN,
 * and a test's energy (ga.hurt). */
void mm4_ga_beaten(Mm4Machine *m)
{
    if (!m->ga.on || R(0x22) >= 8u || m->ga.state != GA_FLOW_FIGHT) { return; }
    m->ga.state = GA_FLOW_BEATEN;
    if (m->ga.hurt >= 1u && m->ga.hurt <= 28u) { R(0xB0) = (uint8_t)(0x80u | m->ga.hurt); }
}

/* $35B051 ($AFD4's end, then the routine; X his slot): once no slot 5-$17
 * holds anything but type $77 (his pieces gone) -- or 90 passes here with
 * enough of slots $17-$08 free -- the drops and the exit. */
void mm4_ga_out(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i, px, py;
    if (!m->ga.on || R(0x22) >= 8u || m->ga.state != GA_FLOW_BEATEN) { return; }
    ++m->ga_wait;
    for (y = 0x17u; y != 4u; --y) {
        if (R(0x0300u + y) != 0u && R(0x0300u + y) != 0x77u) { break; }
    }
    if (y != 4u) {                                     /* pieces still out: from 90 frames on, room enough */
        if (m->ga_wait < 90) { return; }
        for (i = 0u, y = 0x17u; y != 7u; --y) {
            if (y != x && R(0x0300u + y) == 0u) { ++i; }
        }
        if (i < m->ga.ndrops) { return; }
    }
    px = R(0x0330);
    py = R(0x0378) < 0x38u ? 0x38u : R(0x0378);
    for (i = 0u; i < m->ga.ndrops && i < 2u; ++i) {
        uint8_t k = (uint8_t)(m->ga.drops[i] - GA_FLOW_BIG_HEALTH), off = (uint8_t)(0x18u + i * 0x20u), j;
        if (k > 3u) { continue; }
        for (y = 0x17u; y != 7u; --y) {               /* ($F3B9's search) */
            if (y != x && R(0x0300u + y) == 0u) { break; }
        }
        if (y == 7u) { break; }
        R(0x05A0u + y) = 0u;                           /* $DC00 */
        R(0x05B8u + y) = 0u;
        R(0x0450u + y) = 0u;
        R(0x0438u + y) = 0xFFu;
        R(0x0330u + y) = px > (uint8_t)(0x20u + off) ? (uint8_t)(px - off) : (uint8_t)(px + off);
        R(0x0348u + y) = R(0x0348);
        R(0x0378u + y) = py;
        R(0x0390u + y) = 0u;
        R(0x0528u + y) = 0x90u;                        /* $F452's */
        for (j = 0u; j < 8u; ++j) { R(0x0468u + j * 0x18u + y) = 0u; }
        R(0x0558u + y) = k_ga_anim[k];
        R(0x0540u + y) = 0u;
        R(0x0570u + y) = 0u;
        R(0x03D8u + y) = 0u;                           /* $F3F7: falling from rest */
        R(0x03F0u + y) = 0xFFu;
        R(0x0408u + y) = 0u;
        R(0x0300u + y) = 0xC6u;
        m->ga_slot[m->ga.spawned++] = y;
    }
    m->ga.state = GA_FLOW_DROPS;
    R(0x05A0u + x) = 0u;                               /* his slot: the teleporter ($AFFA's) */
    R(0x05B8u + x) = 0u;
    R(0x0450u + x) = 0u;
    R(0x0438u + x) = 0xFFu;
    R(0x0558u + x) = 0x73u;
    R(0x0540u + x) = 0u;
    R(0x0570u + x) = 0u;
    R(0x0528u + x) = 0x90u;
    R(0x0408u + x) = 0x1Cu;
    R(0x0300u + x) = 0xB3u;
    R(0x0330u + x) = px < 0x80u ? 0xD8u : 0x28u;      /* the far side, on the floor */
    R(0x0348u + x) = R(0x0348);
    R(0x0378u + x) = 0xB4u;
    R(0x0390u + x) = 0u;
    m->ga_exit_slot = x;
    m->ga.state = GA_FLOW_EXIT;
}

/* $C740 (the frame loop, before his routine; the full-hp knob's place):
 * the kill harness (n frames after his bar is full: $8382's pokes, his
 * slot $0146 type $77), and the exit taken ($30 = $0F: 8, $0133 = 1). */
static void ga_c740(Mm4Machine *m)
{
    if (!m->ga.on || R(0x22) >= 8u) { return; }
    if ((m->ga_kill > 0 || m->kill_boss) && m->ga.state == GA_FLOW_FIGHT && m->ga_kill_count >= 0) {
        if (m->ga_kill_count > 0 || (R(0xBF) == 0x1Cu && (R(0x0132) & 0x80u))) { ++m->ga_kill_count; }
        if (m->ga_kill_count >= (m->ga_kill > 0 ? m->ga_kill : 60)) {
            uint8_t b = R(0x0146), j;
            if (b < 0x18u && R(0x0300u + b) != 0u && R(0x0300u + b) != 0xB8u && (R(0x0132) & 0x80u)) {
                R(0x0450u + b) = 0u;
                R(0xBF) = 0u;
                R(0x05A0u + b) = 0u;
                R(0x05B8u + b) = 0u;
                R(0x0438u + b) = 0xFFu;
                R(0x0528u + b) &= 0xFDu;
                R(0x0300u + b) = 0x77u;                /* ($84E3's for the eight) */
                R(0x0408u + b) = 0u;
                for (j = 0u; j < 8u; ++j) { R(0x0468u + j * 0x18u + b) = 0u; }
                m->ga_kill_count = -1;
            }
        }
    }
    if (m->ga.state == GA_FLOW_EXIT && R(0x30) == 0x0Fu) {
        m->ga.state = GA_FLOW_TAKEN;
        R(0x30) = 8u;
        R(0x0133) = 1u;
        R(0x0134) = 0u;
    }
}

/* $C7BE (past the sprite pass, JSR $DB3A): the small energy item's tile
 * put back once (the boss's CHR set holds page $18 in Bright, Toad, Drill,
 * Pharaoh and Dive Man's rooms); and the exit drawn -- the teleporter
 * (type $B3) is the room's own BG elsewhere, so here a beam of Mega Man's
 * own tile $33 (his beam-in's; his palette, in front), 2 x 4 sprites on the
 * floor at its place, in the sprites left ($97 on; none when full). */
static void ga_draw(Mm4Machine *m)
{
    uint8_t r, c, x;
    if (!m->ga.on || R(0x22) >= 8u || m->ga.state != GA_FLOW_EXIT) { return; }
    if (!m->ga_chr && (R(0x19) | R(0x1A)) == 0u) {     /* the small energy's tile $8B: his set took page $18 */
        m->ga_chr = 1u;                                /* in five rooms; the stage's back (bank $00 $08B0, */
        R(0x0780) = 0x18u;                             /* the NMI's queue, as $DABB's stream) */
        R(0x0781) = 0xB0u;
        R(0x0782) = 0x0Fu;
        for (r = 0u; r < 16u; ++r) { R(0x0783u + r) = m->rom.prg[0x08B0u + r]; }
        R(0x0793) = 0xFFu;
        R(0x19) = 0x0Fu;
    }
    x = (uint8_t)(R(0x0330u + m->ga_exit_slot) - R(0xFC));
    for (r = 0u; r < 4u; ++r) {
        for (c = 0u; c < 2u; ++c) {
            uint8_t o = R(0x97);
            if (o == 0u) { return; }
            R(0x0200u + o) = (uint8_t)(R(0x0378u + m->ga_exit_slot) - 0x14u + r * 8u);
            R(0x0201u + o) = 0x33u;
            R(0x0202u + o) = c ? 0x40u : 0x00u;
            R(0x0203u + o) = (uint8_t)(x - 8u + c * 8u);
            R(0x97) = (uint8_t)(o + 4u);
        }
    }
}

/* The flow's view, each frame (no RAM written). */
static void ga_frame(Mm4Machine *m)
{
    unsigned i;
    if (!m->ga.on) { return; }
    m->ga.px = (uint8_t)(R(0x0330) - R(0xFC));
    m->ga.py = R(0x0378);
    for (i = 0u; i < 2u; ++i) {
        uint8_t y = m->ga_slot[i];
        m->ga.drop_live[i] = (uint8_t)(i < m->ga.spawned && R(0x0300u + y) == 0xC6u &&
                                       R(0x0558u + y) == k_ga_anim[(m->ga.drops[i] - GA_FLOW_BIG_HEALTH) & 3u]);
        if (m->ga.drop_live[i]) {
            m->ga.drop_x[i] = (uint8_t)(R(0x0330u + y) - R(0xFC));
            m->ga.drop_y[i] = R(0x0378u + y);
        }
    }
    if (m->ga.state >= GA_FLOW_EXIT) {
        m->ga.exit_x = (uint8_t)(R(0x0330u + m->ga_exit_slot) - R(0xFC));
        m->ga.exit_y = R(0x0378u + m->ga_exit_slot);
        m->ga.exit_kind = 0u;
    }
    if (m->ga.state >= GA_FLOW_BEATEN && m->ga.state < GA_FLOW_TAKEN && m->ga.seq_frames != 0xFFu &&
        (R(0x30) == 0x0Bu || R(0x30) == 8u || R(0xD9) == 0x0Cu)) {
        ++m->ga.seq_frames;                            /* the ROM's victory, out, or its music */
    }
}

/* At $C592 (INC $45, the checkpoint's row read): the last checkpoint's
 * ($1F = 2), the first screen his room's, its room, CHR set and palette. */
static void boss_room_c592(Mm4Machine *m)
{
    uint8_t s = R(0x22);
    R(0x1F) = 2u;
    R(0x2A) = R(0xF9) = R(0x0348) = R(0x45) = k_boss_room[s].screen;
    R(0x46) = k_boss_room[s].room;
    R(0x47) = k_boss_room[s].chr;
    R(0x48) = k_boss_room[s].pal;
}

/* At $C68B (after STA $B0, before the frame's wait and the fade in): the
 * room's flags as his door leaves them ($2B = $30 | room), his sprite
 * palettes, Mega Man's x as he walked in (he beams down there), the energy
 * asked for, and the shut door queued for the NMI ($0780: eight tiles down
 * NT column 1, its two attribute bytes -- and their copies at $0640). */
static void boss_room_c68b(Mm4Machine *m)
{
    uint8_t s = R(0x22), i, x = 0u;
    R(0x2B) = (uint8_t)(0x30u | k_boss_room[s].room);
    for (i = 0u; i < 8u; ++i) {
        R(0x0618u + i) = k_boss_room[s].spr[i];
        R(0x0638u + i) = k_boss_room[s].spr[i];
    }
    R(0x0330) = k_boss_room[s].x;
    if (m->boss_room_hp >= 1 && m->boss_room_hp <= 28) { R(0xB0) = (uint8_t)(0x80u | (unsigned)m->boss_room_hp); }
    for (i = 0u; i < 10u; ++i, x = (uint8_t)(x + 4u)) {
        unsigned a;
        if (i < 8u) {
            a = 0x2000u + (unsigned)(k_boss_room[s].sh_row + i) * 32u + 1u;
            R(0x0783u + x) = k_boss_room[s].sh_tile;
        } else {
            uint8_t o = (uint8_t)((k_boss_room[s].sh_row >> 2) * 8u + (i - 8u) * 8u);
            a = 0x23C0u + o;
            R(0x0783u + x) = k_boss_room[s].sh_attr;
            R(0x0640u + o) = k_boss_room[s].sh_attr;
        }
        R(0x0780u + x) = (uint8_t)(a >> 8);
        R(0x0781u + x) = (uint8_t)a;
        R(0x0782u + x) = 0u;
    }
    R(0x0780u + x) = 0xFFu;
    R(0x19) = 0xFFu;
}

/* $C541-$C6F2: the stage's start -- dark, everything reset, the first
 * screen (from the checkpoint $1F) drawn a column a frame, the room, the
 * palette, Mega Man beaming in (state $0A), the music, the light. */
static int stage_start(Mm4Machine *m)
{
    uint8_t y;
    mm4_fade_out(m);
    R(0x99) = 0x40u;
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    m->wide_spawn = m->wide_spawn_req;                 /* WIDE SPAWN latched: no slot live */
    mm4_thread_wait(m);
    mm4_front_reset_vars(m);                          /* bank $39 $8006 */
    R(0x2A) = R(0xF9) = R(0x0348) = R(0x45) = R(0x46) = R(0x47) = R(0x48) = R(0x1F);
    if (R(0x1F) != 0u) {                               /* a checkpoint's place */
        R(0x00) = (uint8_t)(R(0x1F) << 2);
        y = (uint8_t)((R(0x22) << 3) + R(0x00));
        R(0x2A) = R(0xF9) = R(0x0348) = R(0x45) = RD(0xC8A7u + y);
        R(0x46) = RD(0xC8A8u + y);
        R(0x47) = RD(0xC8A9u + y);
        R(0x48) = RD(0xC8AAu + y);
    }
    if (m->boss_room && R(0x22) < 8u) { boss_room_c592(m); }   /* the knob MM4_BOSS_ROOM, at $C592 */
    ++R(0x45);
    mm4_render_off(m);
    mm4_chr_upload(m, R(0x22));
    if (R(0x47) != 0u) { mm4_chr_upload(m, R(0x47)); }
    if (m->boss_room && R(0x22) < 8u && k_boss_room[R(0x22)].chr2 != 0u) {   /* the knob MM4_BOSS_ROOM: $DA05's */
        R(0x47) = k_boss_room[R(0x22)].chr2;          /* return moved to $C59C once, a second set (the Lua: at $DA0B) */
        mm4_chr_upload(m, R(0x47));
    }
    mm4_render_on(m);
    R(0x24) = 0u;
    for (;;) {                                         /* $C5AA: a column a frame */
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        if (R(0x2A) == R(0x45)) { break; }
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
        if (R(0x24) != 0u) { continue; }
        ++R(0x2A);
    }
    R(0x23) = 1u;
    R(0x2F) = 1u;
    R(0x9E) = R(0x9F) = RD(0xB300u + R(0x0348));
    {
        uint8_t a = RD(0xB530u + R(0x46));
        R(0x2B) = (uint8_t)((a & 0xF0u) | R(0x46));
        if (R(0x2B) & 0x20u) { R(0x2B) = (uint8_t)(0x20u | R(0x46)); }
        R(0x2E) = 0u;
        R(0x2D) = (uint8_t)(a & 0x0Fu);
    }
    if (R(0x2B) & 0xC0u) {                             /* a vertical room */
        R(0x23) = 8u;
        R(0x24) = 0u;
        WR(0xA000, 0u);
        R(0x2A) = R(0x0348);
    }
    R(0x00) = (uint8_t)(R(0x48) << 2);
    {
        uint8_t x = (uint8_t)((R(0x00) << 2) + R(0x00));
        for (y = 0u; y < 0x10u; ++y, ++x) {
            R(0x0620u + y) = RD(0xB590u + x);
            if (y < 4u) {
                R(0x06F0u + y) = RD(0xB5A0u + x);
                R(0x06F4u + y) = 0u;
                R(0x06F8u + y) = 0u;
            }
            if (y < 8u) { R(0x0630u + y) = RD(0xC853u + y); }
        }
    }
    R(0x0630) = R(0x0620);
    R(0x0300) = 1u;
    R(0x0330) = R(0x27) = R(0x0130) = 0x80u;
    R(0x0528) = 0x90u;
    R(0x0378) = 0x64u;
    R(0x0390) = R(0xA0) = R(0x0138) = 0u;
    mm4_anim_set(m, 0u, 0x33u);
    mm4_fall_speed(m, 0u);
    R(0x30) = 0x0Au;
    R(0x03A8) = R(0x37) = 0x4Cu;
    R(0x03C0) = R(0x38) = 1u;
    mm4_music_x(m, RD(0xC85Bu + R(0x22)), 0u);
    R(0xB0) = 0x9Cu;
    if (m->boss_room && R(0x22) < 8u) { boss_room_c68b(m); }   /* the knob MM4_BOSS_ROOM, at $C68B */
    if (R(0x22) == 0x0Eu && R(0xF9) == 9u && R(0xAC) == 0xFFu) {   /* $C697: Wily's teleporter room, the eight won */
        mm4_wily_ninth(m);                             /* the ninth teleporter (mm4_enemies_wily2.c) */
    }
    mm4_thread_wait(m);
    mm4_fade_in(m);
    R(0xEF) = RD(0xC87Bu + R(0x22));
    if (R(0x22) == 3u) {
        if (R(0x1F) != 0u) { R(0xEF) = 0u; }
    } else if (R(0x22) == 1u) {
        R(0xEF) = RD(0xCFA1u + (R(0x2B) & 0x0Fu));
    }
    return 0;
}

/* $C6F3-$C7F3: the frame loop, until a death's (or the end's) timer runs
 * out.  -1 where the lift stops. */
static int frame_loop(Mm4Machine *m)
{
    for (;;) {
        if (R(0x22) == 8u) {
            R(0xEF) = 0u;
            if (R(0xF9) < 6u) { R(0xEF) = 0x90u; }
        }
        if ((R(0x19) | R(0x1A)) == 0u && (R(0x14) & 0x10u) && R(0x30) != 2u && R(0x30) < 5u &&
            (R(0x013C) | R(0x013D) | R(0x013A)) == 0u &&
            (R(0x0135) == 0u || R(0x0135) == 0x40u)) {
            mm4_prg(m, 0x3Cu, 0u);                     /* $C731: bank $3C at $8000 */
            mm4_sfx_x(m, 0x30u, (R(0x95) & 1u) ? 0xFFu : 0x18u);   /* X as $DB3A left it */
            mm4_menu(m);                               /* $3C9600: the weapon menu (Start) */
            if (m->faults) { return -1; }
        }
        ga_c740(m);                                    /* the win flow's, there (off: nothing) */
        if (m->full_hp && R(0x30) != 7u && !(m->ga.on && m->ga.hurt != 0u && m->ga.state >= GA_FLOW_BEATEN)) {
            R(0xB0) = 0x9Cu;                           /* the knob, at $C740 */
        }
        if (m->full_en) {                              /* MM4_FULL_EN, there too */
            uint8_t k;
            for (k = 0xB1u; k <= 0xBEu; ++k) { R(k) = (uint8_t)((R(k) & 0x80u) | 0x1Cu); }
        }
        mm4_prg(m, 0x3Cu, 0x3Du);
        mm4_player(m);
        if (m->faults) { return -1; }
        mm4_prg(m, 0x3Au, 0x3Bu);
        mm4_objects_run(m);
        if (m->faults) { return -1; }
        R(0xF6) = (uint8_t)(R(0x22) | 0x20u);
        mm4_bankswitch(m);
        mm4_camera(m);
        if (m->faults) { return -1; }
        R(0xF5) = 0x38u;
        R(0xF6) = (uint8_t)(R(0x22) | 0x20u);
        mm4_bankswitch(m);
        if (!m->no_spawn) { mm4_spawner(m); }         /* bank $38 $8000 */
        special_e0fa(m);
        special_e35c(m);
        mm4_draw_block(m);
        special_e429(m);
        special_e49c(m);
        special_e4dd(m);
        if (m->faults) { return -1; }
        R(0x03A8) = R(0x37);
        R(0x03C0) = R(0x38);
        {
            uint8_t y = (uint8_t)((R(0x22) << 1) + R(0x1F));
            R(0x25) = R(0xFC);
            R(0x27) = R(0x0330);
            R(0x28) = R(0x0348);
            if (R(0x28) == RD(0xC88Bu + y) && R(0x1F) != 2u) { ++R(0x1F); }   /* a checkpoint passed */
        }
        R(0x97) = 4u;
        mm4_clear_oam(m);
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the logic: taken here */
        mm4_draw_sprites(m);
        ga_draw(m);                                    /* the win flow's exit, at $C7BE (off: nothing) */
        R(0x3D) = 0u;
        R(0x3F) = 0u;
        R(0x9A) = 0u;
        mm4_thread_wait(m);
        ++R(0x9A);
        ga_frame(m);
        if (m->kill_boss && !m->ga.on && R(0x30) == 0u && ++m->kill_count == 240) {   /* a test's: the stage won */
            m->kill_count = 0;
            if (R(0x22) == 0x0Fu) {                    /* the Capsule's: the end ($B858) */
                R(0x30) = 0x13u;
                R(0x0133) = 0x78u;
                R(0x0134) = 0u;
            } else {
                R(0x30) = 8u;                          /* out, as a boss beaten before ($A7F9) */
            }
        }
        {
            uint8_t s = R(0x30);
            if (s == 7u || s == 8u || s == 0x11u || s == 0x13u) {
                unsigned t = ((unsigned)R(0x0133) | ((unsigned)R(0x0134) << 8)) - 1u;
                R(0x0133) = (uint8_t)t;
                R(0x0134) = (uint8_t)(t >> 8);
                if ((R(0x0133) | R(0x0134)) == 0u) { return 0; }
            }
        }
    }
}

/* $C539-$C84C: the stages, from the one picked ($22). */
static void stages(Mm4Machine *m)
{
    if (m->ending) { goto timer_out; }                 /* the knob MM4_CASTLE=9: from $80FE to $C7F6 */
    R(0xA1) = 2u;
    R(0xB1) = 0x9Cu;
    for (;;) {
        /* $C541: the knobs (tools/mm4_knobs.lua) */
        if (m->warp) {
            R(0x1F) = 2u;
            m->warp = 0;
        }
        if (m->ac >= 0) {                              /* MM4_AC=n */
            R(0xAC) = (uint8_t)m->ac;
            m->ac = -1;
        }
        if (m->checkpoint > 0) {                       /* MM4_CHECKPOINT=n */
            R(0x1F) = (uint8_t)m->checkpoint;
            m->checkpoint = 0;
        }
        if (m->spawn_only >= 0) {
            unsigned i;
            for (i = 0u; i < 0x10u; ++i) { R(0x0100u + i) = 0xFFu; }
            R(0x0100u + ((unsigned)m->spawn_only >> 3)) &= (uint8_t)~RD(0xFCBFu + ((unsigned)m->spawn_only & 7u));
            for (i = 0u; i < 4u; ++i) {                /* MM4_SPAWN_ONLY=a,b,...: the others */
                if (m->spawn_also[i] > 0) {
                    R(0x0100u + ((unsigned)m->spawn_also[i] >> 3)) &= (uint8_t)~RD(0xFCBFu + ((unsigned)m->spawn_also[i] & 7u));
                }
            }
        }
        m->kill_count = 0;
        if (stage_start(m) < 0 || frame_loop(m) < 0) { return; }
    timer_out:                                         /* $C7F6: the timer out */
        m->ending = 0;
        R(0x0147) = R(0x22);
        R(0x9A) = 0u;
        R(0x06F0) = R(0x06F1) = R(0x06F2) = R(0x06F3) = 0u;
        if (R(0x30) == 0x13u) {                        /* $C83C: bank $1B $8003, the ending */
            R(0xF5) = 0x1Bu;
            mm4_bankswitch(m);
            mm4_ending(m);
            return;
        }
        R(0xF5) = 0x39u;
        mm4_bankswitch(m);
        if (m->mega && R(0x30) != 7u && R(0x30) != 0x11u && R(0x22) < 8u) {   /* the Mega Game: a Robot Master won */
            uint8_t y = R(0x22);
            R(0xA9) |= RD(0xFCBFu + y);                /* ($8CAB's) */
            R(0x00B0u + RD(0x93B1u + y)) = 0x9Cu;      /* his weapon ($8D6E's) */
            if (y == 1u || y == 2u) { R(0x00B0u + (y == 1u ? 3u : 2u)) = 0x9Cu; }   /* the adaptor ($8DC5's) */
            m->mega_result = MM4_MEGA_WON;
            return;
        }
        if (R(0x30) == 7u && R(0xA1) != 0u) {          /* a life lost */
            --R(0xA1);
        } else if (R(0x30) != 0x11u) {                 /* $C822: GAME OVER or the stage won */
            R(0x1F) = 0u;
            clear_0100(m);
            if (mm4_after_stage(m) < 0) { return; }    /* bank $39 $8003 */
            if (m->ending) { goto timer_out; }
            continue;                                  /* JMP $C541 */
        }
        R(0x9A) = 0u;                                  /* $C835 */
    }
}

void mm4_game_stages(Mm4Machine *m)
{
    stages(m);
}

void mm4_main(Mm4Machine *m)
{
    /* $C50C */
    WR(0x2000, R(0xFF));
    mm4_thread_wait(m);
    R(0xE4) = 0x88u;
    R(0xF1) = 0x88u;
    mm4_thread1_create(m);
    R(0x9B) = 1u;                                      /* (CLI) the IRQ in use */
    R(0xF5) = 0x39u;
    mm4_bankswitch(m);
    if (mm4_front_run(m) < 0) { return; }
    stages(m);
}
