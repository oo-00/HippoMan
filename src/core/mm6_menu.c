/* mm6_menu.c -- Mega Man 6's weapon menu (docs/MM456_PORT_PLAN.md, R5):
 * Start in the stage (JSR $38924D from his yield $388E95) runs bank $38
 * $9253: the threads held, the stage faded out and kept (its IRQ split,
 * scroll and palette pushed), the menu drawn (the energy bars, the lives
 * and E-tanks, the weapons' names, Beat's plate, the Energy Balancer, the
 * adaptors), then one of its three rows ($06A4): the adaptors (Left/Right
 * over $9B: none, Jet, Power; chosen, the screen slides away ($38965F, the
 * IRQ's split 4/5) and Mega Man is joined to Rush -- the adaptor's scene),
 * the weapons ($06A2 column, $06A3 row: $0699), the E-tanks (A: one used,
 * the bar filled a unit every 4 frames); then the stage back ($38958A):
 * its screen drawn again, the weapon's (or adaptor's) CHR and colours.
 * Transcribed. */
#include "core/mm6_player.h"

#include "core/mm6_enemy_lib.h"

/* ---- the machine's routines with their registers ------------------------------ */

static void push(Mm6Machine *m, uint8_t v)                  /* PHA */
{
    m->ram[0x100u + m->sp] = v;
    m->sp = (uint8_t)(m->sp - 1u);
}

static uint8_t pull(Mm6Machine *m)                          /* PLA */
{
    m->sp = (uint8_t)(m->sp + 1u);
    return m->ram[0x100u + m->sp];
}

static void w_wait(Mm6Machine *m, Mm6Regs *r, uint8_t n)    /* $C5F6 */
{
    J(mm6_wait(m, n));
    r->a = n;
}

static void w_wait1(Mm6Machine *m)                          /* $C62B */
{
    J(mm6_wait1(m));
}

static void w_pal(Mm6Machine *m, Mm6Regs *r, uint8_t a)     /* $C9EF */
{
    J(mm6_palette(m, a, r->x, r->y));
    r->a = a;
}

static void w_chr(Mm6Machine *m, Mm6Regs *r, uint8_t a)     /* $CAA4 */
{
    int direct = R(0xFD) == 0u;
    J(mm6_chr(m, a, r->x));
    r->a = a;
    if (direct) { r->y = 0x10u; }
}

static void w_clear(Mm6Machine *m, Mm6Regs *r)              /* $C9BF */
{
    J(mm6_nt_clear(m));
    r->a = R(0xFD);
    r->x = 0u;
    r->y = 0u;
}

static void w_sprites(Mm6Machine *m, Mm6Regs *r)            /* $E1DD */
{
    J(mm6_draw_sprites(m, r));
}

static void w_anim(Mm6Machine *m, Mm6Regs *r, uint8_t y)    /* $E522: slot X */
{
    J(mm6_anim_set(m, r->x, y));
    r->a = 1u;
    r->y = 0u;
}

static void w_text(Mm6Machine *m, Mm6Regs *r, uint8_t a, uint16_t site)   /* far $00: text A */
{
    r->a = a;
    mm6_far(m, site, r);
}

static void w_new(Mm6Machine *m, Mm6Regs *r, uint8_t x, uint8_t y, uint16_t site)  /* far $41 */
{
    r->x = x;
    r->y = y;
    mm6_far(m, site, r);
}

static void w_place(Mm6Machine *m, Mm6Regs *r, uint8_t y)  /* $E4A7: slot X at place Y */
{
    J(mm6_place(m, r->x, y));
    r->y = y;
    r->a = RD(0xE4C2u + y);
}

/* $389617: the charge off (thread 1's flash). */
static void charge_off(Mm6Machine *m, Mm6Regs *r)
{
    R(0xA5) = 0xFFu;
    R(0x9E) = 0u;
    r->y = 1u;
    mm6_thread_kill(m, 1u);                           /* JMP $C5F0 */
    r->a = 0u;
}

/* $389624: slots 7-1 emptied. */
static void slots_off(Mm6Machine *m, Mm6Regs *r)
{
    int x;
    for (x = 7; x >= 1; --x) { R(0x03A0u + (unsigned)x) = 0u; }
    r->x = 0u;
    r->a = 0u;
}

/* $389657 */
static void cursor_off(Mm6Machine *m, Mm6Regs *r)
{
    R(0x03A6) = 0u;
    r->a = 0u;
    w_sprites(m, r);
}

/* $389A2A: a bar of energy $01 into the queue at $09/$08: full tiles ($0F)
 * of 4 units, the rest ($0C + it), the blank ($0B) to 7. */
static void bar_queue(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = R(0x47), y;
    R(0x0780u + x) = 7u;
    ++x;
    R(0x0780u + x) = R(0x09);
    ++x;
    R(0x0780u + x) = R(0x08);
    ++x;
    if (!(R(0x01) & 0x80u)) {
        y = (uint8_t)(R(0x01) >> 2);
        while (y != 0u) {
            R(0x0780u + x) = 0x0Fu;
            ++x;
            --y;
        }
        r->y = 0u;
        R(0x0780u + x) = (uint8_t)((R(0x01) & 3u) + 0x0Cu);
        ++x;
    }
    R(0x03) = (uint8_t)(R(0x47) + 0x0Au);
    while (x != R(0x03)) {
        R(0x0780u + x) = 0x0Bu;
        ++x;
    }
    r->a = R(0x03);
    R(0x47) = x;
    r->x = x;
}

/* $389A16: the bar now (rendering off: $C6D7), X and Y kept. */
static void bar_now(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    push(m, x);
    push(m, y);
    J(bar_queue(m, r));
    J(mm6_ppu_queue(m));
    WR(0x2000, R(0xFC));
    (void)pull(m);
    (void)pull(m);
    r->y = y;
    r->x = x;
    r->a = x;
}

/* $3899E7: weapon Y's name and bar (none when not had: $80). */
static void weapon_line(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y = r->y;
    r->a = R(0x0688u + y);
    if (r->a == 0x80u) { return; }
    if (y != 0u) { w_text(m, r, (uint8_t)(y + 0x37u), 0x99F4u); }
    r->y = y;
    R(0x01) = R(0x0688u + y);
    R(0x09) = RD(0x9A7Bu + y);
    R(0x08) = RD(0x9A71u + y);
    bar_now(m, r);
}

/* $389A09: his bar. */
static void life_bar(Mm6Machine *m, Mm6Regs *r)
{
    R(0x01) = R(0x03E5);
    R(0x09) = 0x20u;
    R(0x08) = 0xD5u;
    bar_now(m, r);
}

/* $389A85: the lives and the E-tanks' digits into the queue. */
static void digits(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = R(0x47);
    R(0x0780u + x) = 1u;
    R(0x0784u + x) = 1u;
    R(0x0781u + x) = 0x23u;
    R(0x0782u + x) = 0x3Bu;
    R(0x0783u + x) = (uint8_t)(R(0xA9) + 1u);
    R(0x0785u + x) = 0x23u;
    R(0x0786u + x) = 0x28u;
    R(0x0787u + x) = (uint8_t)(R(0x06A1) + 1u);
    r->a = (uint8_t)(x + 8u);
    R(0x47) = r->a;
    r->x = x;
}

/* $389639: the adaptors' cursor (slot 6, type 1) at $9B. */
static void rush_cursor(Mm6Machine *m, Mm6Regs *r)
{
    w_new(m, r, 6u, 1u, 0x963Du);
    R(0x04D1) = 0x2Bu;
    r->y = R(0x9B);
    R(0x048C) = RD(0x96CDu + r->y);
    r->y = (uint8_t)(0x9Fu + R(0x9B));
    w_anim(m, r, r->y);                            /* JMP $E522 */
}

/* ---- the adaptors' scenes ---------------------------------------------------------- */

/* $38965F: the menu slid off to the left: slots 1-4 emptied, the split at
 * line $42 (IRQs 4, 5: the part above scrolled by -$F7), $F7 up by 8 a
 * frame to $F8 (the sprites hidden past it), the nametable swapped. */
static void slide(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y, keep;
    for (y = 4u; y != 0u; --y) { R(0x03A0u + y) = 0u; }
    keep = R(0x0677);
    push(m, keep);
    R(0x0677) = 4u;
    R(0x0672) = 0x42u;
    R(0xF4) = 1u;
    r->a = 1u;
    do {
        w_wait1(m);
        for (y = 7u; y != 0u; --y) {
            uint8_t c = R(0xF7) >= R(0x0486u + y);
            R(0x03B7u + y) = (uint8_t)((R(0x03B7u + y) & 0xFEu) | c);
        }
        r->y = 0u;
        /* $38969A: until IRQ 5 ($0676 = 6); the splits read $F7 as it is */
        m->irq_f7 = R(0xF7);
        m->irq_f7_frame = m->frame | 0x80000000u;
        R(0xF7) = (uint8_t)(R(0xF7) + 8u);
        w_sprites(m, r);
    } while (R(0xF7) != 0xF8u);
    R(0xF4) = 0u;
    w_wait1(m);
    R(0xF8) ^= 1u;
    R(0xF7) = 0u;
    R(0x0677) = pull(m);
    r->a = R(0x0677);
}

/* $389764: A frames (the sprites each), cut short by any button held (the
 * scene's end: 0). */
static int frames(Mm6Machine *m, Mm6Regs *r, uint8_t n)
{
    R(0x05B7) = n;
    do {
        if (R(0x40) != 0u) { r->a = R(0x40); return 0; }
        w_sprites(m, r);
        w_wait1(m);
    } while (--R(0x05B7) != 0u);
    return 1;
}

/* $389820: the adaptor's name at ($08): the address, then two-tile
 * columns a letter every 8 frames (sound $27); a button held: cut short. */
static int name(Mm6Machine *m, Mm6Regs *r)
{
    unsigned p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
    uint8_t y = 0u, x, a;
    R(0x0A) = RD(p);
    R(0x0B) = RD(p + 1u);
    y = 2u;
    for (;;) {
        if (R(0x40) != 0u) { r->a = R(0x40); return 0; }
        w_wait(m, r, 8u);
        R(0xDC) = 0x27u;
        x = R(0x47);
        a = RD(p + y);
        if (a == 0u) { r->a = 0u; r->x = x; r->y = y; return 1; }
        R(0x0783u + x) = a;
        R(0x0784u + x) = (uint8_t)(a + 1u);
        R(0x0780u + x) = 0x82u;
        R(0x0781u + x) = R(0x0B);
        R(0x0782u + x) = R(0x0A);
        ++R(0x0A);
        ++y;
        R(0x47) = (uint8_t)(x + 5u);
        r->a = R(0x47);
        r->x = x;
    }
}

/* $3896EC: slot X falls to line $88 (Rush's landing: sound $37), 8
 * frames more. */
static void land(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, a;
    unsigned s;
    R(0x05DFu + x) = 0u;
    R(0x05F6u + x) = 4u;
    do {
        w_wait1(m);
        w_sprites(m, r);
        r->x = x;
        R(0x0555u + x) = 8u;
        R(0xEC) = R(0x05DFu + x);
        s = (unsigned)R(0x05DFu + x) + 0x40u;
        R(0x05DFu + x) = (uint8_t)s;
        a = (uint8_t)(R(0x05F6u + x) + (s >> 8));
        if (a >= 9u) { a = 8u; }
        R(0x05F6u + x) = a;
        R(0xEE) = a;
        R(0xED) = 0u;
        R(0xEB) = 0u;
        J(mm6_move(m, x));
    } while (R(0x04CBu + x) < 0x88u);
    R(0x04CBu + x) = 0x88u;
    R(0xDC) = 0x37u;
    R(0x0555u + x) = 2u;
    R(0x05B1u + x) = 8u;
    do {
        w_wait1(m);
        w_sprites(m, r);
        r->x = x;
    } while (--R(0x05B1u + x) != 0u);
}

/* $38974B: Mega Man (slot 6, type $0D) at place 7, his look by $04 (the
 * adaptor he had). */
static void him(Mm6Machine *m, Mm6Regs *r)
{
    w_new(m, r, 6u, 0x0Du, 0x974Fu);
    w_place(m, r, 7u);
    r->y = RD(0x9761u + R(0x04));
    w_anim(m, r, r->y);
}

/* The scenes' common start: the adaptor's CHR, palette $19, a wait. */
static void scene_start(Mm6Machine *m, Mm6Regs *r, uint8_t chr, uint8_t wait)
{
    w_chr(m, r, chr);
    w_pal(m, r, 0x19u);
    w_wait(m, r, wait);
}

/* $3897B2 / $38989E: Mega Man's slot 6 moved up 4 a frame, 14 frames. */
static void rise(Mm6Machine *m, Mm6Regs *r)
{
    R(0x05B8) = 0x0Eu;
    do {
        w_sprites(m, r);
        w_wait1(m);
        R(0x048D) = (uint8_t)(R(0x048D) + 4u);
    } while (--R(0x05B8) != 0u);
    r->a = R(0x048D);
}

/* $3897CB: the joining's flash ($03A7 off, sounds $2A, $2B), 112 frames,
 * the name ($9800 / $9811), a second. */
static void joined(Mm6Machine *m, Mm6Regs *r, uint16_t text)
{
    R(0x03A7) = 0u;
    R(0xDC) = 0x2Au;
    R(0x05B7) = 0x70u;
    do {
        if (R(0x05B7) == 0x30u) { R(0xDC) = 0x2Bu; }
        w_sprites(m, r);
        w_wait1(m);
    } while (--R(0x05B7) != 0u);
    R(0x08) = (uint8_t)text;
    R(0x09) = (uint8_t)(text >> 8);
    { int k_; J(k_ = name(m, r)); if (!k_) { return; } }
    w_wait(m, r, 0x3Cu);
}

/* $3898CC: Rush away (slot X: angle $0E, speeds 4, 34 frames, sound
 * $2D), the name ($9811), a second. */
static void away(Mm6Machine *m, Mm6Regs *r)
{
    R(0xDC) = 0x2Du;
    R(0x05B7) = 0x22u;
    R(0x03CEu + r->x) = 0x0Eu;
    do {
        r->y = 4u;
        J(mm6_l_speed_move(m, r));
        w_sprites(m, r);
        w_wait1(m);
    } while (--R(0x05B7) != 0u);
    R(0xDC) = 0x3Fu;
    R(0x08) = 0x11u;
    R(0x09) = 0x98u;
    { int k_; J(k_ = name(m, r)); if (!k_) { return; } }
    w_wait(m, r, 0x3Cu);
}

/* $38977A (Power, CHR 5) / $389866 (Jet, CHR 4): from no adaptor -- Rush
 * (slot 7) lands, Mega Man jumps into him. */
static void join(Mm6Machine *m, Mm6Regs *r, int jet)
{
    scene_start(m, r, jet ? 4u : 5u, 0x1Eu);
    J(him(m, r));
    w_new(m, r, 7u, 0x0Du, jet ? 0x987Cu : 0x9790u);
    w_place(m, r, 4u);
    w_anim(m, r, jet ? 0x3Au : 0x3Fu);
    J(land(m, r));
    w_anim(m, r, jet ? 0x3Bu : 0x3Du);
    r->x = 6u;
    w_anim(m, r, jet ? 0x39u : 0x3Cu);
    { int k_; J(k_ = frames(m, r, 0x4Au)); if (!k_) { return; } }
    rise(m, r);
    if (!jet) { joined(m, r, 0x9800u); return; }
    R(0x03A7) = 0u;
    R(0xDC) = 0x2Au;
    { int k_; J(k_ = frames(m, r, 0x38u)); if (!k_) { return; } }
    r->x = 6u;
    w_anim(m, r, 0x38u);
    away(m, r);
}

/* $3898FF (to the Jet, CHR 7) / $38997B (to Power, CHR 6): from the
 * other adaptor -- Mega Man (slot 6) out, the new one (slot 7) bobs. */
static void swap(Mm6Machine *m, Mm6Regs *r, int jet)
{
    scene_start(m, r, jet ? 7u : 6u, 0x22u);
    w_new(m, r, 6u, 0x0Du, jet ? 0x9912u : 0x998Eu);
    w_place(m, r, 8u);
    w_anim(m, r, jet ? 0x41u : 0x3Eu);
    { int k_; J(k_ = frames(m, r, 0x20u)); if (!k_) { return; } }
    w_new(m, r, 7u, 0x0Du, jet ? 0x9929u : 0x99A5u);
    w_place(m, r, 8u);
    w_anim(m, r, jet ? 0x42u : 0x40u);
    R(0x05B7) = 0x10u;
    do {
        w_sprites(m, r);
        w_wait1(m);
        R(0x04D2) = (uint8_t)(R(0x04D2) - 2u);
    } while (--R(0x05B7) != 0u);
    R(0x05B7) = 0x10u;
    do {
        w_sprites(m, r);
        w_wait1(m);
        R(0x04D2) = (uint8_t)(R(0x04D2) + 2u);
    } while (--R(0x05B7) != 0u);
    R(0xDC) = 0x2Au;
    if (!jet) { joined(m, r, 0x9800u); return; }
    R(0x03A7) = 0u;
    { int k_; J(k_ = frames(m, r, 0x3Cu)); if (!k_) { return; } }
    r->x = 6u;
    w_anim(m, r, 0x43u);
    away(m, r);
}

/* ---- the menu ($389253) -------------------------------------------------------- */

enum { P_RUSH, P_WEAPONS, P_TANKS, P_EXIT, P_BACK };

/* $389386: the adaptors' row. */
static int page_rush(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a, y;
    J(rush_cursor(m, r));
    R(0x0699) = 0u;
    R(0x06A4) = 0u;
    for (;;) {
        /* $389391 */
        w_sprites(m, r);
        w_wait1(m);
        a = R(0x42);
        if (a == 0u || (a & 0x40u)) { continue; }
        R(0xDC) = 0x32u;
        for (;;) {
            /* $3893A4 */
            a = R(0x42);
            if (a & 0x04u) { R(0x06A3) = 0u; return P_WEAPONS; }
            if (a & 0x08u) { return P_TANKS; }
            a &= 3u;
            if (a == 0u) { break; }
            y = a;
            if (R(0x94) == 3u) { R(0xDC) = 0x38u; a = 0xFFu; break; }
            y = (uint8_t)((R(0x9B) + RD(0xF22Au + y)) & 7u);
            R(0x9B) = RD(0xF222u + y);
            y = R(0x9B);
            r->y = y;
            if (!(R(0x0624u + y) & 0x80u)) { J(rush_cursor(m, r)); break; }
        }
        if (a == 0xFFu) { continue; }
        /* $3893E5 */
        if (!(R(0x42) & 0x90u)) { continue; }
        if (R(0x9B) == R(0x04)) { return P_EXIT; }
        J(charge_off(m, r));
        if (R(0x9B) == 0u) { return P_EXIT; }
        R(0x0699) = 0u;
        R(0xDC) = 0x33u;
        J(slide(m, r));
        if (R(0x40) & 0x90u) { return P_BACK; }
        r->y = (uint8_t)(R(0x9B) - 1u);               /* LDY $9B, DEY */
        if (R(0x04) != 0u) {
            if (R(0x9B) == 1u) { J(swap(m, r, 1)); } else { J(swap(m, r, 0)); }
        } else {
            if (R(0x9B) == 1u) { J(join(m, r, 1)); } else { J(join(m, r, 0)); }
        }
        return P_BACK;
    }
}

/* $389439: the weapons ($06A2 the column, $06A3 the row). */
static int page_weapons(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a, y;
    J(cursor_off(m, r));
    R(0x06A4) = 1u;
    for (;;) {
        /* $389441 */
        y = R(0x06A2);
        a = (uint8_t)(RD(0x94F8u + y) + R(0x06A3));
        R(0x0699) = a;
        y = a;
        r->y = y;
        if (R(0x0688u + y) == 0x80u) { goto l477; }
        w_text(m, r, 0x2Au, 0x945Au);
        w_text(m, r, (uint8_t)(y + 0x20u), 0x9461u);   /* the carry clear after far $00 */
    l465:
        do {
            w_wait1(m);
            a = R(0x42);
        } while (a == 0u || (a & 0x40u));
        R(0x05) = a;
        R(0xDC) = 0x32u;
    l477:
        if (R(0x42) & 0x90u) {
            J(charge_off(m, r));
            if ((R(0x06A2) | R(0x06A3)) == 0u) { R(0x06A4) = 0u; }
            R(0x9B) = 0u;
            return P_EXIT;
        }
        a = (uint8_t)(R(0x42) & 0x0Fu);
        if (a == 0u) { goto l465; }
        y = (uint8_t)((a & 0x0Cu) >> 2);
        y = (uint8_t)((RD(0xF22Au + y) + R(0x06A3)) & 7u);
        a = RD(0x94F0u + y);
        r->y = y;
        if (a == 5u) {
            R(0x42) = 4u;
            a = (uint8_t)(R(0x05) & 8u);
            if (a != 0u) { w_text(m, r, 0x2Au, 0x94BAu); return P_RUSH; }
        }
        if (a == 6u) {
            R(0x42) = 1u;
            a = (uint8_t)(R(0x05) & 4u);
            if (a != 0u) { w_text(m, r, 0x2Au, 0x94D1u); return P_TANKS; }
        }
        R(0x06A3) = a;
        if (R(0x42) & 3u) {
            R(0x42) = 8u;
            R(0x06A2) ^= 1u;
        }
    }
}

/* $3894FC: the E-tanks. */
static int page_tanks(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a;
    J(cursor_off(m, r));
    R(0x0699) = 0u;
    R(0x06A4) = 2u;
    for (;;) {
        w_text(m, r, 0x2Bu, 0x950Bu);
        do {
            w_wait1(m);
            a = R(0x42);
        } while (a == 0u || (a & 0x40u));
        w_text(m, r, 0x2Cu, 0x951Du);
        if (R(0x42) & 0x80u) {
            R(0xDC) = 0x38u;
            if (R(0x06A1) == 0u || R(0x03E5) == 0x1Bu) { continue; }
            --R(0x06A1);
            J(digits(m, r));
            while (R(0x03E5) != 0x1Bu) {          /* $38953D */
                ++R(0x03E5);
                R(0x01) = R(0x03E5);
                R(0x09) = 0x20u;
                R(0x08) = 0xD5u;
                J(bar_queue(m, r));
                R(0xDC) = 0x31u;
                w_wait(m, r, 4u);
            }
            R(0xDC) = 0x32u;
            return P_RUSH;
        }
        a = R(0x42);
        if (a & 0x08u) {
            R(0xDC) = 0x32u;
            if (R(0x9B) != 0u) { return P_RUSH; }
            R(0x06A3) = 4u;
            R(0x42) = 8u;
            return P_WEAPONS;
        }
        if (a & 0x04u) { R(0xDC) = 0x32u; return P_RUSH; }
    }
}

void mm6_menu(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y, x;
    int p;
    R(0xDC) = 0x34u;
    for (x = 2u; x != 0u; --x) { R(0x21u + x) |= 0x80u; }   /* $DEBD */
    r->x = 0u;
    r->a = R(0x22);
    J(mm6_fade_out(m));
    for (x = 0x16u; x != 0xFFu; --x) { R(0x03B7u + x) |= 2u; }   /* $3896D0 */
    r->x = 0xFFu;
    r->a = (uint8_t)(R(0x03B7) | 2u);
    w_sprites(m, r);
    push(m, R(0x06A0));
    push(m, R(0xF4));
    push(m, R(0xFB));
    push(m, R(0x0672));
    push(m, R(0x069C));
    push(m, R(0x069D));
    push(m, R(0xF1));
    push(m, R(0xFA));
    push(m, R(0xF8));
    R(0x06A0) = 0u;
    R(0xF1) = 0u;
    R(0xF4) = 0u;
    R(0xF7) = 0u;
    R(0xF9) = 0u;
    R(0xF8) = 0u;
    R(0xFA) = 0u;
    R(0xFB) = 0u;
    WR(0xA000, 0u);
    R(0x069C) = 0u;
    R(0x069D) = 0u;
    J(slots_off(m, r));
    J(mm6_palette_keep(m));
    r->x = 0xFFu;
    r->a = R(0x0360);
    w_clear(m, r);
    w_pal(m, r, 0x21u);
    w_text(m, r, 0x10u, 0x92AEu);
    R(0xF1) = 4u;
    w_text(m, r, 0x11u, 0x92B8u);
    R(0xF1) = 0u;
    w_chr(m, r, 0x88u);
    w_chr(m, r, 0x1Eu);
    w_wait1(m);
    J(life_bar(m, r));
    J(digits(m, r));
    R(0x0688) = 0x1Bu;
    for (y = 9u;; --y) {
        r->y = y;
        J(weapon_line(m, r));
        if (y == 0u) { break; }
    }
    r->y = 0xFFu;
    if (R(0x0696) != 0u) { w_text(m, r, 0x46u, 0x92E7u); }
    if (R(0x0691) == 0x80u) {                         /* Beat's plate: the four parts had */
        for (x = 4u; x != 0u; --x) {
            w_new(m, r, x, 0x50u, 0x92F6u);
            y = RD(0x937Cu + x);
            r->a = (uint8_t)(R(0x0692u + y) & 4u);
            r->y = 0xB5u;
            if (r->a != 0u) { r->y = (uint8_t)(x + 0xB0u); }
            r->x = x;
            w_anim(m, r, r->y);
            R(0x0486u + x) = RD(0x9381u + x);
            R(0x04CBu + x) = 0x97u;
            r->a = 0x97u;
        }
        r->x = 0u;
    }
    R(0x0624) = 0u;
    R(0x0625) = 0xFFu;
    R(0x0626) = 0xFFu;
    if (R(0x0695) & 1u) { ++R(0x0625); w_text(m, r, 0x89u, 0x9336u); }
    if (R(0x0694) & 1u) { ++R(0x0626); w_text(m, r, 0x8Au, 0x9346u); }
    w_new(m, r, 7u, 1u, 0x934Eu);
    w_place(m, r, 6u);
    w_anim(m, r, 0x9Cu);
    R(0x04) = R(0x9B);
    w_sprites(m, r);
    J(mm6_fade_in(m));
    p = R(0x06A4) == 0u ? P_RUSH : R(0x06A4) == 1u ? P_WEAPONS : P_TANKS;
    for (;;) {
        if (p == P_RUSH) { p = page_rush(m, r); }
        else if (p == P_WEAPONS) { p = page_weapons(m, r); }
        else if (p == P_TANKS) { p = page_tanks(m, r); }
        else { break; }
    }
    if (p == P_EXIT) { R(0xDC) = 0x33u; }
    /* $38958E: the stage back */
    J(mm6_fade_out(m));
    w_clear(m, r);
    J(slots_off(m, r));
    R(0xF8) = 0u;
    w_sprites(m, r);
    {                                                 /* $DEAF */
        int k;
        for (k = 0x1F; k >= 0; --k) { R(0x0360u + (unsigned)k) = R(0x0380u + (unsigned)k); }
        r->x = 0xFFu;
        r->a = R(0x0380);
        ++R(0x46);
    }
    J(mm6_screen_draw(m, r));
    R(0xF8) = pull(m);
    R(0xFA) = pull(m);
    R(0xF1) = pull(m);
    R(0x069D) = pull(m);
    R(0x069C) = pull(m);
    R(0x0672) = pull(m);
    R(0xFB) = pull(m);
    WR(0xA000, R(0xFB));
    R(0xF4) = pull(m);
    mm6_lag_at(m, 'm', 0u);                           /* (a lag in $3896DE, $F4 back: m) */
    for (x = 0x16u; x != 0xFFu; --x) { R(0x03B7u + x) &= 0xFDu; }   /* $3896DE */
    r->x = 0xFFu;
    r->a = (uint8_t)(R(0x03B7) & 0xFDu);
    if (R(0x0682) != 0u) { w_text(m, r, R(0x0682), 0x95C8u); }
    x = R(0x9B);
    r->x = x;
    R(0x06AB) = RD(0x9614u + x);
    w_chr(m, r, RD(0x96C7u + x));
    r->x = x;
    R(0xAE) = RD(0x96CAu + x);
    w_pal(m, r, R(0xAE));
    x = R(0x0699);
    r->x = x;
    if (x != 0u) {
        J(charge_off(m, r));
        w_chr(m, r, RD(0xF708u + x));
        R(0xAE) = RD(0x962Fu + x);
        w_pal(m, r, R(0xAE));
    }
    R(0x03A1) = 0u;
    R(0x06A0) = pull(m);
    r->x = 0u;
    J(mm6_player_state(m, R(0x94), r));
    w_sprites(m, r);
    J(mm6_hud(m, r));
    J(mm6_fade_in(m));
    for (x = 3u; x != 0u; --x) { R(0x21u + x) &= 0x7Fu; }   /* $DF11 */
    r->x = 0u;
}
