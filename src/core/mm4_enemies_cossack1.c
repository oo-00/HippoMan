/* mm4_enemies_cossack1.c -- the enemies and bosses of Dr. Cossack's castle, stages 1-2 ($22 = 8, 9),
 * transcribed (docs/MM456_PORT_PLAN.md, P6). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define WR(a, v)  mm4_wr(m, (uint16_t)(a), (uint8_t)(v))

#define O_TYPE    0x0300u
#define O_XSUB    0x0318u
#define O_X       0x0330u
#define O_XHI     0x0348u
#define O_Y       0x0378u
#define O_YHI     0x0390u
#define O_VXSUB   0x03A8u
#define O_VX      0x03C0u
#define O_VYSUB   0x03D8u
#define O_VY      0x03F0u
#define O_BOX     0x0408u
#define O_DIR     0x0420u
#define O_SPAWN   0x0438u
#define O_HP      0x0450u
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_V2      0x0498u
#define O_V3      0x04B0u
#define O_V4      0x04C8u
#define O_V5      0x04E0u
#define O_V6      0x04F8u
#define O_V7      0x0510u
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u
#define O_FLASH   0x05B8u

static void set_routine(Mm4Machine *m, uint8_t x, uint16_t a)
{
    R(O_RLO + x) = (uint8_t)a;
    R(O_RHI + x) = (uint8_t)(a >> 8);
}

/* ---- type $13: the crawler round the blocks ($3A91DF) ------------------------------------- */

/* $92BD: the box by the frame ($934F). */
static void crawler_box(Mm4Machine *m, uint8_t x)
{
    R(O_BOX + x) = RD(0x934Fu + R(O_FRAME + x));
}

/* $931A: a step by the pose y: down $9397, across $9367 (facing left) or
 * $937F (right). */
static void crawler_step(Mm4Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a;
    unsigned s;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0x9397u + y));
    R(0x00) = 0u;
    a = (R(O_DIR + x) & 1u) ? RD(0x937Fu + y) : RD(0x9367u + y);
    if (a & 0x80u) { R(0x00) = 0xFFu; }
    s = (unsigned)a + R(O_X + x);
    R(O_X + x) = (uint8_t)s;
    R(O_XHI + x) = (uint8_t)(R(O_XHI + x) + R(0x00) + (s >> 8));
}

/* $92C7: the block ahead (probe set $0C/$0D) and the one under the next
 * step ($0480): a wall ahead, or no block, and it turns about (frame $17);
 * $0468 the side it found ($45-$47), the frame from $9364.  Returns Y: the
 * frame before. */
static uint8_t crawler_probe(Mm4Machine *m, uint8_t x)
{
    uint8_t y, old;
    mm4_probe_col(m, x, (uint8_t)(((R(O_DIR + x) >> 1) & 1u) | 0x0Cu));
    y = 3u;
    if (!(R(0x10) & 0x10u)) {
        mm4_probe_col(m, x, R(O_V1 + x));
        for (y = 0u; y != 3u; ++y) {
            if (R(0x0045u + y) & 0x10u) { break; }
        }
    }
    if (y == 3u) {                                     /* $92ED */
        R(O_FLAGS + x) ^= 0x40u;
        R(O_DIR + x) ^= 3u;
        R(O_FRAME + x) = 0x17u;
        y = 0u;
    }
    R(O_V0 + x) = y;                                   /* $9304 */
    old = R(O_FRAME + x);
    R(O_FRAME + x) = RD(0x9364u + y);
    R(O_TIMER + x) = 0u;
    return old;
}

/* $91DF: the first step (every 8 frames): the probe below, then on. */
static void crawler(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    crawler_box(m, x);
    mm4_face_dir(m, x);
    R(O_TIMER + x) = 0u;
    a = R(O_V3 + x)++;
    if (a != 8u) { return; }
    R(O_V3 + x) = 0u;
    R(O_V1 + x) = (uint8_t)(((R(O_DIR + x) & 2u) >> 1) | 8u);
    (void)crawler_probe(m, x);
    crawler_step(m, x, R(O_V0 + x) != 0u ? 0u : 0x12u);
    set_routine(m, x, 0x921Eu);
}

/* $921E: a step every 8 frames by the frame; at frames $0A/5/$0F round a
 * corner ($9269), at $11 on to the next side ($9256). */
static void crawler_walk(Mm4Machine *m, uint8_t x)
{
    uint8_t a, y;
    crawler_box(m, x);
    R(O_TIMER + x) = 0u;
    a = R(O_V3 + x)++;
    if (a != 8u) { return; }
    R(O_V3 + x) = 0u;
    y = 8u;
    a = R(O_FRAME + x);
    if (a != 0x0Au) {
        y = 0x0Au;
        if (a != 5u && a != 0x0Fu) {
            if (a == 0x11u) {                          /* $9256 */
                a = RD(0x9364u + R(O_V0 + x));
                R(O_FRAME + x) = a;
                crawler_step(m, x, a == 6u ? 6u : 0x15u);
                return;
            }
            crawler_step(m, x, a);
            ++R(O_FRAME + x);
            return;
        }
    }
    R(O_V1 + x) = y;                                   /* $9269 */
    if (!(R(O_DIR + x) & 1u)) { ++R(O_V1 + x); }
    R(O_V2 + x) = R(O_V0 + x);
    y = crawler_probe(m, x);
    a = R(O_V0 + x);
    if (a == R(O_V2 + x)) {
        if (a == 1u) { R(O_FRAME + x) = 0u; }
    } else if (a == 0u) {                              /* $9293 */
        y = R(O_V2 + x) == 1u ? 0x16u : 0x11u;
    } else {
        y = 0x14u;                                     /* $92A5 */
        if (R(O_V2 + x) != 0u) {
            y = 0x10u;
            if (R(O_V2 + x) != 1u) {
                y = 0x13u;
                R(O_FRAME + x) = 0x11u;
            }
        } else {
            R(O_FRAME + x) = 0x11u;
        }
    }
    crawler_step(m, x, y);                             /* $92B9 */
}

/* ---- types $CA/$C7: the one that rises and falls ($3BBA92) -------------------------------- */

/* $BAD9: up or down (probe set $34/$36 by the type) at 0.8 px, turned at
 * a wall or the screen's edge; $0480 frames, then at rest ($BB20),
 * nudged across ($BB6A). */
static void bobber_move(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    R(O_TIMER + x) = 0u;
    (void)mm4_move_dir_y(m, x, (uint8_t)(((R(O_TYPE + x) & 1u) << 1) + 0x34u));
    a = R(0x10);
    if (!((a == 0x20u || a == 0x40u) && R(O_Y + x) >= 8u && R(O_Y + x) < 0xE8u)) {
        R(O_DIR + x) ^= 0x0Cu;
    }
    if (--R(O_V1 + x) != 0u) { return; }
    set_routine(m, x, 0xBB20u);
    ++R(O_FRAME + x);
    a = R(O_TYPE + x);
    R(O_X + x) = (uint8_t)(R(O_X + x) + RD(0xBB6Au + (a & 1u)));
}

/* $BA92: 30 frames still, then off toward Mega Man's height. */
static void bobber(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(O_TIMER + x) = 0u;
    if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x1Eu; }
    if (--R(O_V0 + x) != 0u) { return; }
    y = R(O_Y + x) >= R(O_Y) ? 8u : 4u;
    R(O_DIR + x) = y;
    R(O_VYSUB + x) = 0xCCu;
    R(O_VY + x) = 0u;
    ++R(O_V2 + x);
    R(O_V1 + x) = RD(0xBB66u + (R(O_V2 + x) & 3u));
    set_routine(m, x, 0xBAD9u);
    bobber_move(m, x);
}

/* $BB20: the pose's frames; at frame 6 60 frames held, at 9 again. */
static void bobber_rest(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    if (R(O_V1 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V1 + x) != 0u) { return; }
        ++R(O_FRAME + x);
    }
    a = R(O_FRAME + x);
    if (a == 6u) {
        R(O_V1 + x) = 0x3Cu;
        return;
    }
    if (a != 9u) { return; }
    set_routine(m, x, 0xBA92u);
    R(O_FRAME + x) = 0u;
    R(O_TIMER + x) = 0u;
    R(O_X + x) = (uint8_t)(R(O_X + x) + RD(0xBB6Au + (R(O_ANIM + x) & 1u)));
}

/* ---- the castle bosses' helpers -------------------------------------------------------------- */

/* $3FFD9C: the boss's music ($11) unless on already, and Mega Man held
 * (state 9, $0146 = the boss's slot) once he stands.  Returns A: $30. */
static uint8_t boss_hold(Mm4Machine *m, uint8_t x)
{
    uint8_t id = R(0x22) == 0x0Fu ? 0x45u : 0x11u;
    if (id != R(0xD9)) { mm4_music_x(m, id, x); }
    if (R(0x30) == 9u || R(0x30) != 0u) { return R(0x30); }
    R(0x69) = 0u;
    R(0x6A) = 0u;
    R(0x30) = 9u;
    R(0x0146) = x;
    return 9u;
}

/* $F413 / $F434 with the carry they leave (c: the carry before). */
static int xfree_c(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t d = (uint8_t)(R(O_DIR + x) & 3u), h = R(O_XHI + x);
    mm4_move_dir_x_free(m, x);
    if (d == 0u) { return c; }
    if (d & 1u) { return R(O_XHI + x) != h && h == 0xFFu; }   /* $F22D: BCC, or ADC #0's carry */
    return R(O_XHI + x) == h ? 1 : h != 0u;                    /* $F24B: BCS, or SBC #0's */
}

static int yfree_c(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t d = (uint8_t)(R(O_DIR + x) & 0x0Cu), h = R(O_YHI + x);
    if (d == 0u) { return c; }
    if (d & 4u) {
        mm4_add_vy(m, x);
        return R(O_YHI + x) != h;
    }
    return mm4_sub_vy(m, x);
}

/* ---- stage 8's boss (type $87, $3DB148): the square machine ---------------------------------- */

/* $B2EE: its other pieces (slots $15/$16: $0345/$0346 at slot $17's x,
 * $038D/$038E $1C above it) and the scroll that draws its body ($FA/$FD
 * from its height, $69/$6A across). */
static void square_body(Mm4Machine *m)
{
    unsigned s;
    R(0x0346) = R(0x0347);
    R(0x0345) = R(0x0347);
    R(0xFD) = 0u;
    R(0x038E) = (uint8_t)(R(0x038F) - 0x1Cu);
    R(0x038D) = R(0x038E);
    s = 0x6Cu - (unsigned)R(0x038F);
    R(0xFA) = (uint8_t)s;
    if (s > 0xFFu) {
        R(0xFA) = (uint8_t)(R(0xFA) - 0x10u);          /* SBC #$0F, the borrow in */
        R(0xFD) = 2u;
    }
    R(0x69) = (uint8_t)(0x80u - R(0x0347));            /* $B319 */
    R(0x6A) = R(0xFD);
}

/* $B420: its body's blocks written into the nametable ($0780: rows at
 * $22/$23 + $B5E8,$03D6, tiles $B5EB+,$03BE) and their bits into $0696. */
static void square_blocks(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i, a;
    (void)x;
    R(0x0780) = 0x22u;
    R(0x0787) = 0x22u;
    R(0x078E) = 0x23u;
    R(0x0795) = 0x23u;
    a = RD(0xB5E8u + R(0x03D6));
    R(0x0781) = a;
    a = (uint8_t)(a + 0x20u);
    R(0x0788) = a;
    a = (uint8_t)(a + 0x20u);
    R(0x078F) = a;
    a = (uint8_t)(a + 0x20u);
    R(0x0796) = a;
    R(0x0782) = 3u;
    R(0x0789) = 3u;
    R(0x0790) = 3u;
    R(0x0797) = 3u;
    R(0x00) = x;
    y = R(0x03BE);
    for (i = 0u; i != 4u; ++i, ++y) {
        R(0x0783u + i) = RD(0xB5EBu + y);
        R(0x078Au + i) = RD(0xB5EFu + y);
        R(0x0791u + i) = RD(0xB5F3u + y);
        R(0x0798u + i) = RD(0xB5F7u + y);
    }
    y = R(0x047E);
    for (i = 0u; i != 4u; ++i, ++y) { R(0x0696u + i) |= RD(0xB621u + y); }
    R(0x079C) = 0xFFu;
    R(0x19) = 0xFFu;
}

/* $B588: $047E the blocks' place; turned toward $0510 unless going that
 * way (its turn $0468 by $B5DE/$B617). */
static void square_to(Mm4Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a;
    R(0x047E) = y;
    R(0x00) = 1u;
    a = R(O_X + x);
    if (a == R(O_V7 + x)) { return; }
    if (a >= R(O_V7 + x)) { R(0x00) = 2u; }
    if (R(O_DIR + x) & R(0x00)) { return; }
    R(O_DIR + x) ^= 0x0Fu;
    y = R(O_V2 + x);
    R(O_V0 + x) = (uint8_t)(RD(0xB5DEu + y) - R(O_V0 + x));
    R(O_V2 + x) = RD(0xB617u + y);
}

/* $B4C4: where to drop its body by Mega Man's quarter of the screen
 * ($B5C0: $B4E0, $B50A, $B510, $B567), the free place of two ($0696-$0699
 * bits $18); none: $04E0 = $FF. */
static void square_pick(Mm4Machine *m, uint8_t x)
{
    uint8_t q = (uint8_t)(R(O_X) >> 6), y, a;
    int c = (R(O_X) >> 5) & 1u;                        /* the last LSR's carry */
    unsigned s;
    R(0x03BE) = 0u;
    if (q == 0u) {                                     /* $B4E0 */
        y = 0u;
        if (R(0x0696) & 0x18u) {
            y = 4u;
            if (R(0x0698) & 0x18u) { R(O_V5 + x) = 0xFFu; return; }
            R(0x03BE) = 0x10u;
        }
        R(0x03D6) = 0u;
        R(O_V7 + x) = 0x41u;
        square_to(m, x, y);
        return;
    }
    if (q == 3u) {                                     /* $B567 */
        y = 0x10u;
        if (R(0x0697) & 0x18u) {
            y = 0x14u;
            if (R(0x0699) & 0x18u) { R(O_V5 + x) = 0xFFu; return; }
            R(0x03BE) = 0x10u;
        }
        R(0x03D6) = 2u;
        R(O_V7 + x) = 0xBFu;
        square_to(m, x, y);
        return;
    }
    R(0x00) = q == 1u ? 0u : 2u;                       /* $B50A / $B510 */
    s = (unsigned)R(0xE4) + R(0xE6) + (unsigned)c;
    R(0xE6) = (uint8_t)s;
    y = (uint8_t)((s & 1u) | R(0x00));
    a = RD(0xB613u + y);
    R(0x01) = y;
    y = a;
    R(0x02) = (uint8_t)(R(0x0696) & RD(0xB621u + y));
    if (((R(0x0697) & RD(0xB622u + y)) | R(0x02)) != 0u) {
        R(0x03BE) = 0x10u;
        y = (uint8_t)(y + 4u);
        R(0x02) = (uint8_t)(R(0x0698) & RD(0xB621u + y));
        if (((R(0x0699) & RD(0xB622u + y)) | R(0x02)) != 0u) { R(O_V5 + x) = 0xFFu; return; }
    }
    R(0x02) = y;                                       /* $B552 */
    y = R(0x01);
    R(O_V7 + x) = RD(0xB60Bu + y);
    R(0x03D6) = RD(0xB60Fu + y);
    square_to(m, x, R(0x02));
}

/* $B17D: the colours faded in from $0468 below ($B5D2), every 16 frames;
 * at the end its fight set up ($B1A7) and the bar begun ($B1F7). */
static void square_fade(Mm4Machine *m, uint8_t x)
{
    int8_t y;
    unsigned s;
    if ((R(0x95) & 0x0Fu) != 0u) { return; }
    for (y = 0x0B; y >= 0; --y) {
        s = (unsigned)RD(0xB5D2u + (uint8_t)y) - R(O_V0 + x);
        R(0x0604u + (uint8_t)y) = s > 0xFFu ? 0x0Fu : (uint8_t)s;
        R(0x0624u + (uint8_t)y) = R(0x0604u + (uint8_t)y);
    }
    R(0x18) = 0xFFu;
    s = (unsigned)R(O_V0 + x) - 0x10u;
    R(O_V0 + x) = (uint8_t)s;
    if (s <= 0xFFu) { return; }
    set_routine(m, x, 0xB1F7u);                        /* $B1A7 */
    R(O_VXSUB + x) = 0x80u;
    R(O_VX + x) = 0u;
    R(O_VYSUB + x) = 0x40u;
    R(O_VY + x) = 0u;
    R(O_V0 + x) = 0x20u;
    R(O_DIR + x) = 9u;
    R(O_V3 + x) = 0x78u;
    R(O_V4 + x) = 0x5Au;
    R(O_V5 + x) = 0xFFu;
    R(O_FLAGS + x) = 0x90u;
    R(0x053D) = 0x90u;
    R(0x053E) = 0xB0u;
    R(0x0132) = 0x8Fu;
    R(0x95) = 0u;
    R(0xBF) = 0u;
}

/* $B148: Mega Man held, the room drawn ($1C = $14); $B163: then the split
 * ($F0 = 3, line $A0) and the fade. */
static void square(Mm4Machine *m, uint8_t x)
{
    if (boss_hold(m, x) != 9u) { return; }
    R(0x1C) = 0x14u;
    R(0x1B) = 0x80u;
    set_routine(m, x, 0xB163u);
}

static void square_wait(Mm4Machine *m, uint8_t x)
{
    if (R(0xF0) == 0u) {
        if (R(0x1B) != 0u) { return; }
        R(0x95) = 0u;
        R(0xF1) = 0xA0u;
        R(0xF0) = 3u;
        R(O_V0 + x) = 0x30u;
        R(0x69) = (uint8_t)(0x80u - R(0x0347));        /* $B319 */
        R(0x6A) = R(0xFD);
    }
    square_fade(m, x);
}

/* $B1F7: its bar filled a unit every 8 frames; full, Mega Man let go and
 * the fight ($B218). */
static void square_fight(Mm4Machine *m, uint8_t x, int c);

static void square_bar(Mm4Machine *m, uint8_t x)
{
    if ((R(0x95) & 7u) != 0u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    set_routine(m, x, 0xB218u);
    R(0x30) = 0u;
    square_fight(m, x, 1);                             /* the CMP #$1C's carry */
}

/* $B218: along its path ($0420, $0468 frames a leg, $B5DE; at the side
 * edges ($40/$C0) turned and 21 frames still); every $78 frames maybe a
 * hop ($B326), every $5A a shot at Mega Man (type $8A); after $04E0 the
 * place to drop its body ($B4C4), there: the drop ($B37B). */
static void square_fight(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    unsigned s;
    if (R(O_V1 + x) == 0u) {
        c = xfree_c(m, x, c);
        c = yfree_c(m, x, c);
        if (--R(O_V0 + x) != 0u) {                     /* $B26F */
            if (R(O_V5 + x) != 0u) {
                if (--R(O_V5 + x) != 0u) { goto hop; }
                square_pick(m, x);
            }
            if (R(O_X + x) == R(O_V7 + x)) {           /* $B27C */
                set_routine(m, x, 0xB37Bu);
                R(O_V5 + x) = 0x1Eu;
            }
            square_body(m);
            return;
        }
        if (++R(O_V2 + x) == 0x0Au) { R(O_V2 + x) = 0u; }
        R(O_V0 + x) = RD(0xB5DEu + R(O_V2 + x));
        R(O_DIR + x) ^= 0x0Cu;
        if (R(O_DIR + x) & 1u) {
            c = R(O_X + x) >= 0xC0u;
            if (R(O_X + x) != 0xC0u) { goto hop; }
        } else {
            c = R(O_X + x) >= 0x40u;
            if (R(O_X + x) != 0x40u) { goto hop; }
        }
        R(O_DIR + x) ^= 3u;                            /* $B25C */
        R(O_V1 + x) = 0x15u;
    }
    --R(O_V1 + x);                                     /* $B269 */
hop:                                                   /* $B296 */
    if (--R(O_V3 + x) == 0u) {
        R(O_V3 + x) = 0x78u;
        s = (unsigned)R(0xE4) + R(0xE5) + (unsigned)c;
        if ((s & 3u) == 0u) {
            set_routine(m, x, 0xB326u);
            R(O_V3 + x) = 0x10u;
            square_body(m);
            return;
        }
    }
    if (--R(O_V4 + x) == 0u) {                         /* $B2BA */
        R(O_V4 + x) = 0x5Au;
        if (!mm4_free_slot_y(m, &y)) {
            mm4_spawn_at(m, x, y, 0x32u);
            R(O_TYPE + y) = 0x8Au;
            R(O_BOX + y) = 0x80u;
            R(0x0F) = x;
            R(0x02) = 0u;
            R(0x03) = 2u;
            mm4_aim_speed(m, y);
            R(O_DIR + y) = R(0x0C);
        }
    }
    square_body(m);
}

/* $B326 / $B342 / $B358: the hop: 16 frames down 2 px a frame, 30 still,
 * 10 up (then back to its path, $78). */
static void square_hop(Mm4Machine *m, uint8_t x, uint16_t at)
{
    switch (at) {
    case 0xB326u:
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 2u);
        if (--R(O_V3 + x) == 0u) {
            R(O_V3 + x) = 0x1Eu;
            set_routine(m, x, 0xB342u);
        }
        break;
    case 0xB342u:
        if (--R(O_V3 + x) == 0u) {
            R(O_V3 + x) = 0x10u;
            set_routine(m, x, 0xB358u);
        }
        break;
    default:
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 2u);
        if (--R(O_V3 + x) == 0u) {
            set_routine(m, x, 0xB218u);
            R(O_V3 + x) = 0x78u;
        }
        break;
    }
    square_body(m);
}

/* $B3C0: its body dropped 4 px a frame to $80 or below: then pieces of the ground
 * (types $3B/$8F: $B639-$B657) fly, the blocks are written ($B420) and it
 * rises back ($B49C). */
static void square_drop(Mm4Machine *m, uint8_t x)
{
    uint8_t y, k;
    R(0x038E) = (uint8_t)(R(0x038E) + 4u);
    if (R(0x038E) < 0x80u) { return; }
    R(0x00) = x;
    for (R(0x01) = 4u; !(R(0x01) & 0x80u); --R(0x01)) {
        if (mm4_free_slot_y(m, &y)) { break; }
        k = R(0x01);
        R(O_TYPE + y) = RD(0xB657u + k);
        R(O_VXSUB + y) = RD(0xB643u + k);
        R(O_VX + y) = RD(0xB648u + k);
        R(O_VYSUB + y) = RD(0xB639u + k);
        R(O_VY + y) = RD(0xB63Eu + k);
        R(O_DIR + y) = RD(0xB64Du + k);
        mm4_spawn_at(m, x, y, RD(0xB652u + k));
        R(O_Y + y) = 0xB0u;
    }
    set_routine(m, x, 0xB49Cu);                        /* $B40F */
    R(O_V5 + x) = 0x14u;
    square_blocks(m, x);
}

/* $B392: shaking ($0346 two px each way) $1F frames, then the drop. */
static void square_shake(Mm4Machine *m, uint8_t x)
{
    if (R(O_V5 + x) & 1u) {
        R(0x0346) = (uint8_t)(R(0x0346) + 2u);
    } else {
        R(0x0346) = (uint8_t)(R(0x0346) - 2u);
    }
    if (--R(O_V5 + x) != 0u) { return; }
    --R(0x0346);
    set_routine(m, x, 0xB3C0u);
    R(O_V6 + x) = R(0x038E);                           /* $B3BA: where it rises back to */
    square_drop(m, x);
}

/* $B37B: $1E frames over the place, then the shaking. */
static void square_over(Mm4Machine *m, uint8_t x)
{
    if (--R(O_V5 + x) != 0u) { return; }
    set_routine(m, x, 0xB392u);
    --R(0x0346);
    R(O_V5 + x) = 0x1Fu;
    square_shake(m, x);
}

/* $B49C: 20 frames, then its body up 4 px a frame to where it was; then
 * its path again. */
static void square_rise(Mm4Machine *m, uint8_t x)
{
    if (R(O_V5 + x) != 0u && --R(O_V5 + x) != 0u) { return; }
    R(0x038E) = (uint8_t)(R(0x038E) - 4u);
    if (R(0x038E) != R(O_V6 + x)) { return; }
    set_routine(m, x, 0xB218u);
    R(O_V5 + x) = 0xFFu;
}

/* ---- type $B5: the flame from the floor ($3BB977) -------------------------------------------- */

/* $B9CD: its box by the animation ($B96C) while it burns: Mega Man
 * touching it is hurt ($81CC); then no box (shots go through). */
static void flame_touch(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    if (R(0x30) < 6u && R(0x3C) == 0u) {
        a = RD(0xB96Cu + R(O_ANIM + x));
        if (a != 0u) {
            R(O_BOX + x) = a;
            if (!mm4_player_touch(m, x)) { mm4_player_touched(m, x); }
        }
    }
    R(O_BOX + x) = 0u;
}

/* $B977: 90 frames out, then its frames to 8: the next animation
 * ($B9B1: at its frame 1 back, animation $84 + the next). */
static void flame(Mm4Machine *m, uint8_t x)
{
    uint8_t a = R(O_FRAME + x);
    if (a == 0u) {
        if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x5Au; }
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) == 0u) { ++R(O_FRAME + x); }
    } else if (a == 8u) {
        ++R(O_ANIM + x);
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
        set_routine(m, x, 0xB9B1u);
    }
    flame_touch(m, x);
}

static void flame_next(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) != 0u) {
        set_routine(m, x, 0xB977u);
        ++R(O_ANIM + x);
        mm4_anim_set(m, x, (uint8_t)((R(O_ANIM + x) & 3u) | 0x84u));
    }
    flame_touch(m, x);
}

/* ---- stage 9's boss (type $95, $3DBA91): the wall that scrolls ------------------------------- */

/* $3A81CC's carry, as it leaves it (slot x, as $BD3B calls it). */
static int touched_c(Mm4Machine *m, uint8_t x)
{
    uint8_t d, a, y, n;
    if (R(O_ANIM) == 0x27u) { mm4_player_touched(m, x); return 1; }
    d = RD(0x8413u + R(O_TYPE + x));
    if (d == 0u) {
        a = R(O_ANIM);
        mm4_player_touched(m, x);
        return a >= 0x27u;
    }
    a = R(0x30);
    if ((uint8_t)(R(0xB0) & 0x1Fu) > d) {              /* hurt: the CPY/CMP #$04 of $0468 */
        mm4_player_touched(m, x);
        return a >= 4u;
    }
    for (n = 0u, y = 0x17u; y != 4u; --y) {            /* dead: 16 pieces ($FB7C), or not all */
        if (R(O_TYPE + y) == 0u) { ++n; }
    }
    mm4_player_touched(m, x);
    return n < 0x10u;
}

/* $BC41: the ten pieces of the wall (slots $0D-$16) placed by the scroll
 * ($BD5B; 0-5 left of it, 6-9 right), and Mega Man, overlapping one of
 * them, pushed out up to 8 px (kept in 16-$F0) and hurt.  Returns the
 * carry it leaves. */
static int wall_pieces(Mm4Machine *m, uint8_t x)
{
    int8_t y;
    int c = 0;
    for (y = 9; y >= 0; --y) {
        uint8_t s = (uint8_t)(0x0Du + (uint8_t)y), a, b;
        unsigned t;
        if (y < 6) {
            t = (unsigned)RD(0xBD5Bu + (uint8_t)y) - R(0x69);
            R(O_X + s) = (uint8_t)t;
            t = 0x11u - (unsigned)R(O_V3 + x) - ((t >> 8) & 1u);
        } else {
            t = (unsigned)RD(0xBD5Bu + (uint8_t)y) + R(0x69);
            R(O_X + s) = (uint8_t)t;
            t = 0x11u + (unsigned)R(O_V3 + x) + (t >> 8);
        }
        R(O_XHI + s) = (uint8_t)t;
        if (!(t & 1u)) { R(O_XHI + s) = 0x10u; }
        R(0x0E) = x;
        b = (uint8_t)(R(O_BOX + s) & 0x7Fu);
        R(0x00) = RD(0xF9B4u + b);
        if (R(O_ANIM) == 0x10u) { R(0x00) = (uint8_t)(R(0x00) - 8u); }
        a = (uint8_t)(R(O_Y) - R(O_Y + s));
        if (R(O_Y) < R(O_Y + s)) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
        if (a >= R(0x00)) { c = 1; continue; }
        R(0x02) = 0u;                                  /* $BCA4 */
        t = (unsigned)R(O_X) - R(O_X + s);
        R(0x00) = (uint8_t)t;
        t = (unsigned)R(O_XHI) - R(O_XHI + s) - ((t >> 8) & 1u);
        R(0x01) = (uint8_t)t;
        c = t <= 0xFFu;
        if (!c) {
            ++R(0x02);
            t = (unsigned)(R(0x00) ^ 0xFFu) + 1u;
            R(0x00) = (uint8_t)t;
            t = (unsigned)(R(0x01) ^ 0xFFu) + (t >> 8);
            R(0x01) = (uint8_t)t;
            c = (int)(t >> 8);
        }
        if (R(0x01) != 0u) { continue; }
        t = (unsigned)RD(0xF9F4u + b) + 1u;            /* $BCD1 */
        t = (t & 0xFFu) - R(0x00);
        if (t > 0xFFu) { c = 0; continue; }
        a = (uint8_t)t;
        c = a >= 8u;
        if (c) { a = 8u; }
        R(0x00) = a;
        if (R(0x02) != 0u) {
            t = (unsigned)(a ^ 0xFFu) + 1u + (unsigned)c;
            R(0x00) = (uint8_t)t;
            c = (int)(t >> 8);
        }
        if (R(0x00) == 0u) { continue; }
        if (R(0x30) == 5u) { R(0x30) = 0u; }
        a = R(O_X);                                    /* $BCFE */
        if (a >= 0xF0u) { a = 0xF0u; R(O_X) = a; }
        else if (a < 0x10u) { a = 0x10u; R(O_X) = a; }
        a = (uint8_t)(a + R(0x00));
        R(O_X) = a;
        if (a >= 0xF1u) {
            R(O_X) = 0xF0u;
            c = 1;
        } else if (a >= 0x10u) {
            c = 1;
            continue;
        } else {
            R(O_X) = 0x10u;
            c = 0;
        }
        if (R(0x3C) != 0u) { continue; }               /* $BD2F */
        if (R(0x30) >= 6u) { c = 1; continue; }
        R(0x0D) = (uint8_t)y;
        c = touched_c(m, b);                           /* JSR $8000 with X = the box */
    }
    return c;
}

/* $BBA3: the scroll's speed by $0468 ($BD49/$BD4C). */
static void wall_speed(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(O_V0 + x);
    R(O_VXSUB + x) = RD(0xBD49u + y);
    R(O_VX + x) = RD(0xBD4Cu + y);
}

/* $BB94: $0468 from the random number ($BD4F). */
static void wall_legs(Mm4Machine *m, uint8_t x, int c)
{
    unsigned s = (unsigned)R(0xE4) + R(0xE6) + (unsigned)c;
    R(0xE6) = (uint8_t)s;
    R(O_V0 + x) = RD(0xBD4Fu + (s & 7u));
    wall_speed(m, x);
}

/* $BB08: the wall scrolled ($69, $04B0 the screen: $6A) its way; at a
 * screen's edge ($69.$0318 = 0): on the far side it opens ($BBB3), else a
 * leg less, none left: a new way ($BD57) and legs. */
static void wall_move(Mm4Machine *m, uint8_t x, int c)
{
    unsigned s;
    uint8_t a;
    (void)c;
    if (R(O_DIR + x) & 1u) {
        s = (unsigned)R(O_XSUB + x) + R(O_VXSUB + x);
        R(O_XSUB + x) = (uint8_t)s;
        s = (unsigned)R(0x69) + R(O_VX + x) + (s >> 8);
        R(0x69) = (uint8_t)s;
        s = (unsigned)R(O_V3 + x) + (s >> 8);
    } else {
        s = (unsigned)R(O_XSUB + x) - R(O_VXSUB + x);
        R(O_XSUB + x) = (uint8_t)s;
        s = (unsigned)R(0x69) - R(O_VX + x) - ((s >> 8) & 1u);
        R(0x69) = (uint8_t)s;
        s = (unsigned)R(O_V3 + x) - ((s >> 8) & 1u);
    }
    R(O_V3 + x) = (uint8_t)s;
    a = (uint8_t)(s & 1u);                             /* $BB44 */
    R(0x6A) = a;
    if (a == 0u) { R(O_V3 + x) = 0u; }
    c = wall_pieces(m, x);
    if ((R(0x69) | R(O_XSUB + x)) != 0u) { return; }
    if (R(0x6A) != 0u) {
        if (R(O_V0 + x) != 0u) { return; }
        R(O_FLAGS + x) &= 0xFBu;
        set_routine(m, x, 0xBBB3u);
        R(0x0610) = 0x30u;
        R(0x18) = 0xFFu;
        R(O_V1 + x) = 0xFFu;
        return;
    }
    if (!(--R(O_V0 + x) & 0x80u)) {                    /* $BB80 */
        wall_speed(m, x);
        return;
    }
    s = (unsigned)R(0xE6) + R(0xE5) + (unsigned)c;
    R(0xE4) = (uint8_t)s;
    R(O_DIR + x) = RD(0xBD57u + (s & 1u));
    wall_legs(m, x, (int)(s >> 8));
}

/* $BA91: Mega Man held, the room drawn ($1C = $11, vertical mirroring,
 * room $80); $BABD: then the split ($F0 = 7, line $40) and its bar; full,
 * it moves ($BB08). */
static void wall(Mm4Machine *m, uint8_t x)
{
    if (boss_hold(m, x) != 9u) { return; }
    WR(0xA000, 0u);
    R(0x69) = 0u;
    R(0x6A) = 0u;
    R(0x2B) = (uint8_t)((R(0x2B) & 0x0Fu) | 0x80u);
    R(0x1C) = 0x11u;
    R(0x1B) = 0x80u;
    set_routine(m, x, 0xBABDu);
}

static void wall_wait(Mm4Machine *m, uint8_t x, int c)
{
    if (R(0xF0) == 0u) {
        if (R(0x1B) != 0u) { return; }
        R(0x95) = 0u;
        R(0xBF) = 0u;
        R(0xF1) = 0x40u;
        R(0xF0) = 7u;
        R(O_DIR + x) = 1u;
        R(0x0132) = 0x8Fu;
        wall_legs(m, x, c);
        return;
    }
    if ((R(0x95) & 7u) != 0u) { return; }              /* $BADE */
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    set_routine(m, x, 0xBB08u);                        /* $BAF2 */
    R(0x053E) = 0x91u;
    R(0x053D) = 0x91u;
    R(0x30) = 0u;
    wall_move(m, x, 1);
}

/* $BBB3: open ($0480 frames from $FF): the backdrop flashing at the
 * start and the end, a shot at Mega Man (type $97) every $5A frames; then
 * shut (not drawn, the palettes back, $DE4A) and back the other way. */
static void wall_open(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V1 + x) < 0xFCu && R(0x0610) != 0x0Fu) {
        R(0x0610) = 0x0Fu;
        R(0x18) = 0x0Fu;
    }
    if (R(O_V1 + x) < 5u) {
        R(0x0610) = 0x30u;
        R(0x18) = 0xFFu;
    }
    if (R(O_V2 + x) != 0u) {
        --R(O_V2 + x);
    } else {
        R(O_V2 + x) = 0x5Au;
        if (!mm4_free_slot_y(m, &y)) {
            mm4_spawn_at(m, x, y, 0x91u);
            R(O_TYPE + y) = 0x97u;
            R(O_BOX + y) = 0x80u;
            R(0x02) = 0u;
            R(0x03) = 2u;
            R(0x0F) = x;
            mm4_aim_speed(m, y);
            R(O_DIR + y) = R(0x0C);
            --R(O_V2 + x);
        }
    }
    if (--R(O_V1 + x) != 0u) { return; }               /* $BC0D */
    for (y = 3u; y != 0u; --y) {                       /* $DE4A */
        R(0x0604u + y) = R(0x0624u + y);
        R(0x0608u + y) = R(0x0628u + y);
        R(0x060Cu + y) = R(0x062Cu + y);
        R(0x0618u + y) = R(0x0638u + y);
        R(0x061Cu + y) = R(0x063Cu + y);
    }
    R(0x18) = 0xFFu;
    R(O_FLASH + x) = 0u;
    R(O_FLAGS + x) |= 4u;
    R(O_DIR + x) ^= 3u;
    set_routine(m, x, 0xBB08u);
    R(0x0610) = 0x0Fu;
    R(0x18) = 0x0Fu;
    R(O_V2 + x) = 0u;
}

/* $BD65 (type $96): up and down 96 frames each way at half a px, its
 * way from $BD44 by its slot. */
static void wall_eye(Mm4Machine *m, uint8_t x)
{
    R(O_DIR + x) = RD(0xBD44u + x);
    R(O_VYSUB + x) = 0x80u;
    R(O_VY + x) = 0u;
    set_routine(m, x, 0xBD84u);
    R(O_V0 + x) = 0x60u;
}

static void wall_eye_move(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_y_free(m, x);
    if (--R(O_V0 + x) != 0u) { return; }
    R(O_V0 + x) = 0x60u;
    R(O_DIR + x) ^= 0x0Cu;
}

int mm4_routine_cossack1(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    case 0x3A8824u: return 1;                          /* types $28/$99: RTS */
    case 0x3DB65Cu: return 1;                          /* types $88/$89: RTS */
    case 0x3A91DFu: crawler(m, x); return 1;
    case 0x3A921Eu: crawler_walk(m, x); return 1;
    case 0x3BBA92u: bobber(m, x); return 1;
    case 0x3BBAD9u: bobber_move(m, x); return 1;
    case 0x3BBB20u: bobber_rest(m, x); return 1;
    case 0x3DB148u: square(m, x); return 1;
    case 0x3DB163u: square_wait(m, x); return 1;
    case 0x3DB1F7u: square_bar(m, x); return 1;
    case 0x3DB218u: square_fight(m, x, c); return 1;
    case 0x3DB326u: case 0x3DB342u: case 0x3DB358u: square_hop(m, x, (uint16_t)key); return 1;
    case 0x3DB37Bu: square_over(m, x); return 1;
    case 0x3DB392u: square_shake(m, x); return 1;
    case 0x3DB3C0u: square_drop(m, x); return 1;
    case 0x3DB49Cu: square_rise(m, x); return 1;
    case 0x3BB977u: flame(m, x); return 1;
    case 0x3BB9B1u: flame_next(m, x); return 1;
    case 0x3DBA91u: wall(m, x); return 1;
    case 0x3DBABDu: wall_wait(m, x, c); return 1;
    case 0x3DBB08u: wall_move(m, x, c); return 1;
    case 0x3DBBB3u: wall_open(m, x); return 1;
    case 0x3DBD65u: wall_eye(m, x); wall_eye_move(m, x); return 1;
    case 0x3DBD84u: wall_eye_move(m, x); return 1;
    case 0x3DB5C8u: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;   /* type $8A: its shot */
    default: return 0;
    }
}
