/* mm6_enemies.c -- Mega Man 6's enemies' shared code: the fixed bank's
 * helpers ($E485-$F923), the spawner's slot ($E590), the hit test ($F726,
 * $ECC9), the explosion and its drop (type $17, bank $30 $81C7), the items
 * (bank $3B $9226-$9524) and the routines' dispatch.  See mm6_enemies.h and
 * mm6_enemy_lib.h. */
#include "core/mm6_enemy_lib.h"

/* ---- small helpers ------------------------------------------------------------- */

int mm6_l_offscreen(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    unsigned s;
    r->a = R(O_Y + x);
    if (r->a >= 0xF8u) { return 1; }
    r->a = R(O_YHI + x);
    if (r->a != 0u) { return 1; }
    s = (unsigned)R(O_X + x) - R(0x56);
    r->y = (uint8_t)s;
    r->a = (uint8_t)(R(O_XHI + x) - R(0x57) - (s > 0xFFu));
    {
        int w = mm6_wide_off(m, x);                   /* (wide spawn; A, Y as the ROM's) */
        if (w >= 0) { return w; }
    }
    if (r->a != 0u) { return 1; }
    return r->y < 4u;
}

uint8_t mm6_l_wide_dx(const Mm6Machine *m, uint8_t x, uint8_t a)
{
    int d;
    if (m->wide_spawn == 0u) { return a; }
    d = (int16_t)(uint16_t)((((unsigned)R(O_XHI) << 8) | R(O_X)) -
                            (((unsigned)R(O_XHI + x) << 8) | R(O_X + x)));
    return (d > 255 || d < -255) ? 0xFFu : a;
}

/* $EB72: the weapon's own effect on a hit (by $056C's high nibble: $EBB1/
 * $EBC1; $EB87 for weapon 6, else an RTS). */
static int g_carried;                                 /* R5: the object went into $EB9D's loop */

static int hit_effect(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y = (uint8_t)(R(O_HIT + r->x) >> 4), x = r->x;
    r->y = y;
    R(0x08) = RD(0xEBB1u + y);
    R(0x09) = RD(0xEBC1u + y);
    if ((R(0x08) | (R(0x09) << 8)) != 0xEBB0u) {
        /* $EB87 (R5: weapon 2's whirlwind, class 6): the weak (energy
         * below 2) carried up and away -- a yield into $EB9D's loop */
        R(O_FLAGS + x) &= 0xFEu;
        r->a = (uint8_t)(R(O_HP + x) - 2u);
        if (!(r->a & 0x80u)) { return 0; }
        R(O_HP + x) = r->a;
        g_carried = 1;
        return 2;
    }
    return 0;
}

int mm6_l_hit_effect(Mm6Machine *m, Mm6Regs *r) { return hit_effect(m, r); }   /* (R5: Knight's) */

void mm6_l_divide(Mm6Machine *m, Mm6Regs *r)          /* (R5: Knight's) */
{
    uint8_t c, t;
    unsigned d;
    R(0x06) = 0u;
    R(0x07) = 0u;
    if ((R(0x00) | R(0x01) | R(0x02) | R(0x03)) == 0u) {
        R(0x04) = 0u;
        R(0x05) = 0u;
        r->a = 0u;
        return;
    }
    R(0x08) = r->x;
    for (r->y = 0x10u; r->y != 0u; --r->y) {
        c = (uint8_t)(R(0x06) >> 7);
        R(0x06) = (uint8_t)(R(0x06) << 1);
        t = (uint8_t)(R(0x00) >> 7);
        R(0x00) = (uint8_t)((R(0x00) << 1) | c);
        c = (uint8_t)(R(0x01) >> 7);
        R(0x01) = (uint8_t)((R(0x01) << 1) | t);
        R(0x07) = (uint8_t)((R(0x07) << 1) | c);
        d = (unsigned)R(0x01) - R(0x02);
        t = (uint8_t)d;
        d = (unsigned)R(0x07) - R(0x03) - (d > 0xFFu);
        if (d <= 0xFFu) {
            R(0x01) = t;
            R(0x07) = (uint8_t)d;
            ++R(0x06);
        }
    }
    R(0x04) = R(0x06);
    R(0x05) = R(0x00);
    r->a = R(0x00);
    r->x = R(0x08);
}

/* $EB9D: the carried object rising 4 a frame until off the screen. */
static int carried(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)pc;
    R(0xEE) = 0xFCu;
    R(0xED) = 0u;
    r->x = x;
    J(mm6_l_move0(m, r));
    r->x = x;
    if (mm6_l_offscreen(m, r)) { DELETE(); }
    R(O_HP + x) = r->a;
    YIELD(0xEB9Au);
}

void mm6_l_spawn_far(Mm6Machine *m, Mm6Regs *r, uint16_t site)
{
    mm6_far(m, site, r);
}

/* $E9D3 / $EA1C: the hit's damage ($056C & $0F) off its energy; below 0 it
 * becomes the explosion ($17; $EA1C: $25, energy $FF). */
static int damage_yield(Mm6Machine *m, Mm6Regs *r, int second)
{
    uint8_t x;
    r->x = x = R(0x8F);
    R(O_FLAGS + x) &= 0xFEu;
    r->a = R(O_FLAGS + x);
    if (mm6_l_offscreen(m, r)) { m->obj_a = 0xFFu; return MM6_OBJ_DELETE; }
    r->a = R(O_HIT + x);
    if (r->a == 0u) { return MM6_OBJ_YIELD; }
    if (!second) { R(O_FLAGS + x) |= 1u; }
    { int e_; J(e_ = hit_effect(m, r)); if (e_ == 2) { return MM6_OBJ_YIELD; } }
    R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
    if (second) { R(O_FLAGS + x) |= 1u; }
    R(0xDC) = 0x35u;
    R(O_HIT + x) = 0u;
    r->a = (uint8_t)(R(O_HP + x) - R(0x00));
    R(O_HP + x) = r->a;
    if (!(r->a & 0x80u)) { return MM6_OBJ_YIELD; }
    if (second) { R(O_HP + x) = 0xFFu; }
    r->y = second ? 0x25u : 0x17u;
    mm6_far(m, second ? 0xEA5Du : 0xEA0Fu, r);
    m->obj_a = r->a;
    return MM6_OBJ_DONE;
}

int mm6_y_e9d3(Mm6Machine *m, Mm6Regs *r) { return damage_yield(m, r, 0); }
int mm6_y_ea1c(Mm6Machine *m, Mm6Regs *r) { return damage_yield(m, r, 1); }

int mm6_y_ea6a(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    R(O_HIT + r->x) = 0u;
    if (mm6_l_offscreen(m, r)) { m->obj_a = 0xFFu; return MM6_OBJ_DELETE; }
    return MM6_OBJ_YIELD;
}

int mm6_y_ea7c(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    R(O_HIT + r->x) = 0u;
    r->a = R(O_YHI + r->x);
    if (r->a == 0xFFu) { return MM6_OBJ_YIELD; }
    if (mm6_l_offscreen(m, r)) { m->obj_a = 0xFFu; return MM6_OBJ_DELETE; }
    return MM6_OBJ_YIELD;
}

int mm6_y_ea95(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    r->a = R(O_HIT + r->x);
    if (r->a != 0u && r->a == 0x14u) { return mm6_y_e9d3(m, r); }
    if (mm6_l_offscreen(m, r)) { m->obj_a = 0xFFu; return MM6_OBJ_DELETE; }
    R(O_HIT + r->x) = 0u;
    return MM6_OBJ_YIELD;
}

/* $EAB3 (A: which table, 0-2): the damage by weapon from $EB3C/$EB3F's
 * table ($80 up: dies at once, 0: none); weapon 1 (tables 1-2) its own
 * damage. */
int mm6_y_eab3(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x, y, a;
    unsigned p;
    uint8_t tab = r->a;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    r->x = x = R(0x8F);
    R(O_FLAGS + x) &= 0xFEu;
    if (mm6_l_offscreen(m, r)) { m->sp = (uint8_t)(m->sp + 1u); m->obj_a = 0xFFu; return MM6_OBJ_DELETE; }
    m->sp = (uint8_t)(m->sp + 1u);                    /* PLA TAY */
    r->y = y = tab;
    a = R(O_HIT + x);
    if (a == 0u || a == 0x30u) { R(O_HIT + x) = 0u; return MM6_OBJ_YIELD; }
    R(O_FLAGS + x) |= 1u;
    R(0x00) = RD(0xEB3Cu + y);
    R(0x01) = RD(0xEB3Fu + y);
    if (y != 0u) {
        { int e_; J(e_ = hit_effect(m, r)); if (e_ == 2) { return MM6_OBJ_YIELD; } }
        if ((R(O_HIT + x) & 0xF0u) == 0x10u) {
            R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
            goto take;
        }
    }
    y = (uint8_t)(R(O_HIT + x) >> 4);
    r->y = y;
    p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
    a = RD(p + y);
    if (a == 0u) { R(O_HIT + x) = 0u; return MM6_OBJ_YIELD; }
    if (a & 0x80u) { goto dead; }
    R(0x00) = a;
take:
    R(0xDC) = 0x35u;
    R(O_HIT + x) = 0u;
    r->a = (uint8_t)(R(O_HP + x) - R(0x00));
    R(O_HP + x) = r->a;
    if (!(r->a & 0x80u)) { R(O_HIT + x) = 0u; return MM6_OBJ_YIELD; }
dead:
    R(O_HP + x) = 0xFFu;
    R(0xDC) = 0x35u;
    r->y = 0x17u;
    mm6_far(m, 0xEB29u, r);
    m->obj_a = r->a;
    return MM6_OBJ_DONE;
}

/* ---- slots ------------------------------------------------------------------- */

int mm6_l_free(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = 0x15u;
    do {
        r->a = R(O_TYPE + x);
        if (r->a == 0u) { r->x = x; return 0; }
        --x;
    } while (x >= 8u);
    r->x = x;
    return 1;
}

int mm6_spawn_slot(Mm6Machine *m, Mm6Regs *r)
{
    int x;
    r->a = r->y;
    for (x = 0x0D; x >= 0; --x) {
        if (R(0x0404u + (unsigned)x) == r->a) { r->x = (uint8_t)x; return 1; }
    }
    return mm6_l_free(m, r);
}

int mm6_l_new(Mm6Machine *m, Mm6Regs *r)
{
    int c;
    J(c = mm6_l_free(m, r));
    if (c) { return 1; }
    mm6_far(m, 0xE5B0u, r);
    return 0;
}

void mm6_l_side(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    unsigned b = R(O_X + y) < R(O_X + x);
    R(0x11) = 0x0Cu;
    r->a = (uint8_t)(R(O_XHI + y) - R(O_XHI + x) - b);
    if (r->a & 0x80u) { return; }
    r->a = 4u;
    R(0x11) = 4u;
}

void mm6_l_flip(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    r->y = R(O_ANGLE + x);
    r->a = (uint8_t)((R(O_FLAGS + x) & 0x3Fu) | RD(0xE5CFu + r->y));
    R(O_FLAGS + x) = r->a;
}

void mm6_l_anim_dir(Mm6Machine *m, Mm6Regs *r)
{
    R(0x00) = (uint8_t)(r->a << 3);
    r->a = (uint8_t)((R(O_ANGLE + r->x) & 7u) | R(0x00));
    r->y = RD(0xE603u + r->a);
    mm6_l_anim(m, r);
}

void mm6_l_anim(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_anim_set(m, r->x, r->y));
    r->a = 1u;
}

void mm6_l_anim_keep(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_anim_change(m, r->x, r->y));
}

void mm6_l_speeds(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_speeds(m, r->x, r->y));
    r->y = (uint8_t)(R(O_ANGLE + r->x) + 0x18u);
    r->a = R(0xEB);
}

void mm6_l_move(Mm6Machine *m, Mm6Regs *r)
{
    mm6_move(m, r->x);
    r->a = R(O_YHI + r->x);
}

void mm6_l_move0(Mm6Machine *m, Mm6Regs *r)
{
    R(0xEB) = 0u;
    R(0xEC) = 0u;
    r->x = R(0x8F);
    mm6_l_move(m, r);
}

void mm6_l_speed_move(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_l_speeds(m, r));
    mm6_l_move(m, r);
}

void mm6_l_speed_move_terrain(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_l_speeds(m, r));
    mm6_l_move_terrain(m, r);
}

void mm6_l_place(Mm6Machine *m, Mm6Regs *r, int mode)
{
    uint8_t x = r->x, y = r->y, i;
    unsigned s;
    int mirror = 0;
    R(0x00) = y;
    i = (uint8_t)(r->a << 1);                         /* $E927 */
    R(0x02) = 0u;
    R(0x04) = 0u;
    R(0x01) = RD(0xE943u + i);
    if (R(0x01) & 0x80u) { --R(0x02); }
    ++i;
    R(0x03) = RD(0xE943u + i);
    if (R(0x03) & 0x80u) { --R(0x04); }
    y = R(0x00);
    r->y = y;
    if (mode == 0) { mirror = R(O_ANGLE + y) == 4u; }
    else if (mode == 1) { mirror = R(O_ANGLE + y) == 1u; }
    s = (unsigned)R(0x03) + R(O_Y + y);
    R(O_Y + x) = (uint8_t)s;
    R(O_YHI + x) = (uint8_t)(R(0x04) + R(O_YHI + y) + (s >> 8));
    if (mirror) {
        s = (unsigned)R(O_X + y) - R(0x01);
        R(O_X + x) = (uint8_t)s;
        R(O_XHI + x) = (uint8_t)(R(O_XHI + y) - R(0x02) - (s > 0xFFu));
    } else {
        s = (unsigned)R(O_X + y) + R(0x01);
        R(O_X + x) = (uint8_t)s;
        R(O_XHI + x) = (uint8_t)(R(O_XHI + y) + R(0x02) + (s >> 8));
    }
    r->a = R(O_XHI + x);
}

void mm6_l_fall(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, a;
    unsigned s = (unsigned)(R(O_T2 + x) | 1u) + R(0x00);
    R(O_T2 + x) = (uint8_t)s;
    R(0xEC) = (uint8_t)s;
    a = (uint8_t)(R(O_T3 + x) + (s >> 8));
    if (!(a & 0x80u) && a >= 8u) { a = 7u; }
    R(O_T3 + x) = a;
    R(0xEE) = a;
    r->a = a;
}

void mm6_l_probe(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    J(mm6_probe(m, r));
}

/* $EC11 (the pairs of probes at ($08): X by $ED's sign at 0/4, Y by the
 * old $EE's at 8/$0C). */
void mm6_l_move_terrain(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y;
    unsigned p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
    J(mm6_l_move(m, (r->x = R(0x8F), r)));
    R(0x06) = R(0xEE);
    y = 0u;
    R(0x07) = 0u;
    R(0x11) = 0u;
    if (R(0xED) & 0x80u) { y = 4u; R(0x07) = 4u; }
    R(0x00) = RD(p + y);
    R(0x01) = RD(p + y + 1u);
    y = (uint8_t)(y + 2u);
    R(0x07) = y;
    J(mm6_l_probe(m, r));
    y = R(0x07);
    R(0x00) = RD(p + y);
    R(0x01) = RD(p + y + 1u);
    J(mm6_l_probe(m, r));
    R(0x12) = R(0x11);
    if (R(0x11) != 0u && (R(0x11) & 1u)) {
        J(mm6_snap_left(m));
        r->x = R(0x8F);
        J(mm6_l_move0(m, r));
    }
    R(0x11) = 0u;
    y = 8u;
    R(0x07) = 8u;
    if (R(0x06) & 0x80u) { y = 0x0Cu; R(0x07) = 0x0Cu; }
    R(0x00) = RD(p + y);
    R(0x01) = RD(p + y + 1u);
    y = (uint8_t)(y + 2u);
    R(0x07) = y;
    J(mm6_l_probe(m, r));
    y = R(0x07);
    R(0x00) = RD(p + y);
    R(0x01) = RD(p + y + 1u);
    J(mm6_l_probe(m, r));
    if (R(0x11) != 0u && (R(0x11) & 1u)) {
        J(mm6_snap_up(m));
        r->x = R(0x8F);
        if (!(R(O_T3 + r->x) & 0x80u)) { R(O_T2 + r->x) = 0u; }
        R(O_T3 + r->x) = 0u;
        J(mm6_l_move0(m, r));
    }
    r->x = R(0x8F);
}

void mm6_l_fall_terrain(Mm6Machine *m, Mm6Regs *r, uint8_t g)
{
    R(0x00) = g;
    J(mm6_l_fall(m, r));
    mm6_l_move_terrain(m, r);
}

void mm6_l_turn_to(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, a;
    a = (uint8_t)((R(0x11) - R(O_ANGLE + x)) & 0x0Fu);
    if (a != 0u) {
        if (a >= 8u) { R(O_ANGLE + x) = (uint8_t)(R(O_ANGLE + x) - 2u); }
        ++R(O_ANGLE + x);
    }
    r->a = (uint8_t)(R(O_ANGLE + x) & 0x0Fu);
    R(O_ANGLE + x) = r->a;
}

void mm6_l_turn(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_l_aim(m, r));
    mm6_l_turn_to(m, r);
}

void mm6_l_taken(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y;
    r->a = R(O_LIST + x);
    if (r->a & 0x80u) { return; }
    y = (uint8_t)(r->a & 7u);
    R(0x00) = RD(0xDFB1u + y);
    y = (uint8_t)(R(O_LIST + x) >> 3);
    r->y = y;
    r->a = (uint8_t)(R(0x0650u + y) | R(0x00));
    R(0x0650u + y) = r->a;
}

void mm6_l_near(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    unsigned s;
    R(0x11) = 0u;
    r->a = 0u;
    if (R(0x00) != 0u) {
        s = (unsigned)R(O_X + y) - R(O_X + x);
        R(0x08) = (uint8_t)s;
        R(0x09) = (uint8_t)(R(O_XHI + y) - R(O_XHI + x) - (s > 0xFFu));
        if (R(0x09) & 0x80u) {
            R(0x09) ^= 0xFFu;
            R(0x08) ^= 0xFFu;
            if (++R(0x08) == 0u) { ++R(0x09); }
        }
        r->a = R(0x09);
        if (r->a != 0u) { return; }
        r->a = R(0x08);
        if (r->a > R(0x00)) { return; }
    }
    r->a = R(0x01);
    if (r->a != 0u) {
        s = (unsigned)R(O_Y + y) - R(O_Y + x);
        R(0x08) = (uint8_t)s;
        R(0x09) = (uint8_t)(R(O_YHI + y) - R(O_YHI + x) - (s > 0xFFu));
        if (R(0x09) & 0x80u) {
            R(0x09) ^= 0xFFu;
            R(0x08) ^= 0xFFu;
            if (++R(0x08) == 0u) { ++R(0x09); }
        }
        r->a = R(0x09);
        if (r->a != 0u) { return; }
        r->a = R(0x08);
        if (r->a > R(0x01)) { return; }
    }
    r->a = 1u;
    R(0x11) = 1u;
}

/* $EE19 (A: the cap's row, $FF none) / $EE69: the X speed $05C8.$05B1 up
 * (down) by row Y; mirrored into $ED.$EB when the angle is $0C. */
static void neg_x(Mm6Machine *m)
{
    R(0xEB) ^= 0xFFu;
    R(0xED) ^= 0xFFu;
    if (++R(0xEB) == 0u) { ++R(0xED); }
}

void mm6_l_accel_x(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    unsigned s;
    R(0x00) = r->a;
    s = (unsigned)R(O_T0 + x) + RD(0xEEF8u + y);
    R(O_T0 + x) = (uint8_t)s;
    R(0xEB) = (uint8_t)s;
    r->a = (uint8_t)(R(O_T1 + x) + RD(0xEF02u + y) + (s >> 8));
    R(O_T1 + x) = r->a;
    R(0xED) = r->a;
    y = R(0x00);
    r->y = y;
    if (y != 0xFFu && r->a == RD(0xEE63u + y)) {
        uint8_t cap = RD(0xEE66u + y);
        if (cap < R(0xEB)) {
            R(O_T0 + x) = cap;
            R(0xEB) = cap;
        }
        r->a = cap;
    }
    r->a = R(O_ANGLE + x);
    if (r->a != 0x0Cu) { return; }
    neg_x(m);
}

void mm6_l_decel_x(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    unsigned s;
    s = (unsigned)R(O_T0 + x) - RD(0xEEF8u + y);
    R(O_T0 + x) = (uint8_t)s;
    R(0xEB) = (uint8_t)s;
    r->a = (uint8_t)(R(O_T1 + x) - RD(0xEF02u + y) - (s > 0xFFu));
    R(O_T1 + x) = r->a;
    R(0xED) = r->a;
    r->a = R(O_ANGLE + x);
    if (r->a != 0x0Cu) { return; }
    neg_x(m);
}

static void neg_y(Mm6Machine *m)
{
    R(0xEC) ^= 0xFFu;
    R(0xEE) ^= 0xFFu;
    if (++R(0xEC) == 0u) { ++R(0xEE); }
}

void mm6_l_accel_y(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    unsigned s;
    s = (unsigned)R(O_T4 + x) + RD(0xEEF8u + y);
    R(O_T4 + x) = (uint8_t)s;
    R(0xEC) = (uint8_t)s;
    r->a = (uint8_t)(R(O_T5 + x) + RD(0xEF02u + y) + (s >> 8));
    R(O_T5 + x) = r->a;
    R(0xEE) = r->a;
    r->a = R(O_ANGLE + x);
    if (r->a != 0u) { return; }
    neg_y(m);
}

void mm6_l_decel_y(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    unsigned s;
    s = (unsigned)R(O_T4 + x) - RD(0xEEF8u + y);
    R(O_T4 + x) = (uint8_t)s;
    R(0xEC) = (uint8_t)s;
    r->a = (uint8_t)(R(O_T5 + x) - RD(0xEF02u + y) - (s > 0xFFu));
    R(O_T5 + x) = r->a;
    R(0xEE) = r->a;
    r->a = R(O_ANGLE + x);
    if (r->a != 0u) { return; }
    neg_y(m);
}

void mm6_l_face(Mm6Machine *m, Mm6Regs *r)
{
    r->y = 0u;
    J(mm6_l_side(m, r));
    R(O_ANGLE + r->x) = R(0x11);
    J(mm6_l_flip(m, r));
}

void mm6_l_about(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    R(O_ANGLE + x) ^= 8u;
    R(O_FLAGS + x) ^= 0x40u;
    r->a = R(O_FLAGS + x);
}

void mm6_l_aim_at(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = 0u, a;
    unsigned s;
    R(0x0B) = R(O_X + x);
    R(0x0C) = R(O_XHI + x);
    R(0x0D) = R(O_Y + x);
    s = (unsigned)R(0x0A) - R(0x0D);
    a = (uint8_t)s;
    if (s > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); y = 4u; }
    R(0x00) = a;
    s = (unsigned)R(0x08) - R(0x0B);
    R(0x01) = (uint8_t)s;
    s = (unsigned)R(0x09) - R(0x0C) - (s > 0xFFu);
    a = R(0x01);
    if (s > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); y = (uint8_t)(y + 2u); }
    if (m->wide_spawn) {                              /* (wide spawn: past 255 px, not its low byte) */
        int d = (int16_t)(uint16_t)((((unsigned)R(0x09) << 8) | R(0x08)) - (((unsigned)R(0x0C) << 8) | R(0x0B)));
        if (d > 255 || d < -255) { a = 0xFFu; }
    }
    R(0x01) = a;
    if (a < R(0x00)) {
        R(0x01) = R(0x00);
        R(0x00) = a;
        ++y;
    }
    R(0x02) = 0u;
    a = (uint8_t)(R(0x01) >> 2);
    if (a < R(0x00)) {
        ++R(0x02);
        a = (uint8_t)(a << 1);
        if (a < R(0x00)) { ++R(0x02); }
    }
    y = (uint8_t)((y << 2) + R(0x02));
    r->y = y;
    r->a = RD(0xF923u + y);
    R(0x11) = r->a;
}

void mm6_l_aim(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y = r->y;
    R(0x08) = R(O_X + y);
    R(0x09) = R(O_XHI + y);
    R(0x0A) = R(O_Y + y);
    mm6_l_aim_at(m, r);
}

void mm6_l_pick(Mm6Machine *m, Mm6Regs *r)
{
    unsigned p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
    uint8_t y = 0xFFu;
    R(0x00) = 0u;
    do {
        ++y;
        R(0x00) = (uint8_t)(RD(p + y) + R(0x00));
    } while (R(0x00) < R(0xDF));
    r->y = y;
    r->a = R(0x00);
}

void mm6_l_init(Mm6Machine *m, Mm6Regs *r, uint16_t site)
{
    J(mm6_obj_init(m, r->x, site));
    r->a = 1u;
}

/* ---- the hit test ($F726, $ECC9) ----------------------------------------------- */

void mm6_l_box(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y, a;
    unsigned s;
    R(0x04) = R(O_X + y);
    R(0x05) = R(O_XHI + y);
    R(0x06) = (R(O_TYPE + y) == 0x72u && R(0x8F) == 0u) ? mm6_splash_y(m, (uint8_t)(0x80u | y)) : R(O_Y + y);   /* (R5: a splash's as Mega Man's test read it) */
    R(0x07) = R(O_YHI + y);
    R(0x11) = 0u;
    {
        uint8_t by = R(0x08), bx = R(0x0A);
        R(0x08) = (uint8_t)(RD(0xF7DCu + bx) + RD(0xF7DCu + by));
        R(0x09) = (uint8_t)(RD(0xF845u + bx) + RD(0xF845u + by));
    }
    r->a = x;
    s = (unsigned)R(0x00) - R(0x04);
    R(0x04) = (uint8_t)s;
    R(0x0A) = (uint8_t)s;
    a = (uint8_t)(R(0x01) - R(0x05) - (s > 0xFFu));
    if (a & 0x80u) {
        R(0x04) = (uint8_t)((R(0x04) ^ 0xFFu) + 1u);
    } else if (a != 0u) {
        return;
    } else if (R(0x04) == 0u) {
        goto ytest;
    }
    if (R(0x04) > R(0x08)) { return; }
ytest:
    s = (unsigned)R(0x02) - R(0x06);
    R(0x06) = (uint8_t)s;
    R(0x0B) = (uint8_t)s;
    a = (uint8_t)(R(0x03) - R(0x07) - (s > 0xFFu));
    if (a & 0x80u) {
        R(0x06) = (uint8_t)((R(0x06) ^ 0xFFu) + 1u);
    } else if (a != 0u) {
        return;
    } else if (R(0x06) == 0u) {
        goto hit;
    }
    if (R(0x06) >= R(0x09)) { return; }
hit:
    R(0x11) = 3u;
    R(0xED) = R(0xEB) = (uint8_t)(R(0x08) - R(0x04));
    if (R(0x0A) & 0x80u) { R(0xED) = (uint8_t)((R(0xED) ^ 0xFFu) + 1u); }
    R(0xEE) = R(0xEC) = (uint8_t)(R(0x09) - R(0x06));
    if (R(0x0B) & 0x80u) { R(0xEE) = (uint8_t)((R(0xEE) ^ 0xFFu) + 1u); }
}

int mm6_touch(Mm6Machine *m, Mm6Regs *r, int from_y)
{
    uint8_t y;
    if (!from_y) {
        R(0x03) = R(O_YHI + r->x);
        R(0x00) = R(O_X + r->x);
        R(0x01) = R(O_XHI + r->x);
        y = 0x15u;
    } else {
        y = (uint8_t)(r->y - 1u);
        if (y == 7u) { r->y = y; return 0; }
    }
    for (;;) {
        r->y = y;
        r->a = R(O_TYPE + y);
        if (r->a != 0u) {
            R(0x08) = R(O_BOX + r->x);
            R(0x0A) = R(O_BOX + y);
            J(mm6_l_box(m, r));
            r->a = R(0x11);
            if (r->a != 0u) {
                r->a = R(O_DMG + y);
                return 1;
            }
        }
        if (--y == 7u) { r->y = y; return 0; }
    }
}

/* ---- the explosion (type $17: bank $30 $81C7) and its drop ------------------------ */

static int explosion(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x81C7:
        R(O_LIST + x) = 0xFFu;
        R(O_DMG + x) = 0u;
        r->y = 9u;
        mm6_l_anim(m, r);
        R(O_T0 + x) = 0x0Au;
        /* fall through */
    case 0x81DB:
        if (!mm6_l_offscreen(m, r)) { YIELD(0x81E0u); }
        break;
    case 0x81E3:
        if (--R(O_T0 + x) != 0u) {
            if (!mm6_l_offscreen(m, r)) { YIELD(0x81E0u); }
        }
        break;
    default:
        return MM6_OBJ_NONE;
    }
    /* $81E8: the drop, one in eight ($8212) */
    R(0x08) = 0x12u;
    R(0x09) = 0x82u;
    J(mm6_l_pick(m, r));
    if (r->y != 0u) { DELETE(); }
    R(0x08) = 0x14u;
    R(0x09) = 0x82u;
    J(mm6_random(m));
    J(mm6_l_pick(m, r));
    r->y = RD(0x8219u + r->y);
    mm6_far(m, 0x8208u, r);
    DONE(r->a);
}

/* ---- the items (bank $3B $9226-$9524) -------------------------------------------- */

/* $3B94CA / $3B94F6: a unit of energy (Mega Man's $03E5, or the weapon
 * $05C8's), the game held 4 frames; full: gone. */
static int fill(Mm6Machine *m, Mm6Regs *r, int weapon)
{
    uint8_t x = r->x, a, y = 0u;
    R(O_HIT + x) = 0u;
    R(O_FLAGS + x) = 1u;
    if (weapon) {
        y = R(O_T1 + x);
        r->y = y;
        if (y == 0u) { return 1; }
        a = (uint8_t)(R(0x0688u + y) + 1u);
    } else {
        a = (uint8_t)(R(0x03E5) + 1u);
    }
    if (a >= 0x1Cu) { return 1; }
    if (weapon) { R(0x0688u + y) = a; } else { R(0x03E5) = a; }
    R(0xDC) = 0x31u;
    J(mm6_draw_sprites(m, r));
    J(mm6_hud(m, r));
    J(mm6_wait(m, 4u));
    r->x = R(0x8F);
    return 0;
}

/* $3B949C: the weapon to fill: the one in hand, else (when $0696) the
 * emptiest of 9-1. */
static void weapon_pick(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y;
    r->a = R(0x0699);
    R(O_T1 + x) = r->a;
    if (r->a != 0u) { return; }
    r->a = R(0x0696);
    if (r->a == 0u) { return; }
    R(0x00) = 0xFFu;
    for (y = 9u; y != 0u; --y) {
        uint8_t a = R(0x0688u + y);
        if (a == 0x80u) { continue; }
        a = (uint8_t)(a + 1u);
        if (a >= R(0x00)) { continue; }
        R(0x00) = a;
        R(0x01) = y;
    }
    r->y = 0u;
    r->a = R(0x01);
    R(O_T1 + x) = r->a;
}

/* $3B9245: the item's start (placed ones: in the stage's $067B; in a
 * wall: hidden, or dropped: gone). 1: deleted. */
static int item_start(Mm6Machine *m, Mm6Regs *r, uint16_t site)
{
    uint8_t x = r->x;
    R(O_T0 + x) = 0xF0u;
    R(O_T1 + x) = 0x1Eu;
    if (!(R(O_LIST + x) & 0x80u)) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + R(0x067B));
        R(0x11) = 0u;
        R(0x00) = 0u;
        R(0x01) = 0u;
        J(mm6_l_probe(m, r));
        if (R(0x11) == 6u) {
            R(O_FLAGS + x) = 0x20u;
            J(mm6_l_init(m, r, site));
            return 0;
        }
        if (R(0x11) & 1u) {
            J(mm6_l_init(m, r, site));                /* ($EBDB, the return address kept) */
            R(O_FLAGS + x) = 1u;
            return 0;
        }
    }
    R(0x11) = 0u;
    R(0x00) = 0u;
    R(0x01) = 0u;
    J(mm6_l_probe(m, r));
    if (R(0x11) & 1u) { return 1; }
    J(mm6_l_init(m, r, site));
    return 0;
}

/* $3B931C: the fall ($2A) and the terrain by the probes at ($08). */
static void item_fall(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y;
    unsigned p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
    R(0x00) = 0x2Au;
    J(mm6_l_fall(m, r));
    r->x = R(0x8F);
    J(mm6_l_move(m, r));
    y = 8u;
    if (R(0xEE) & 0x80u) { y = 0x0Cu; }
    R(0x07) = y;
    y = 0u;
    if (R(0xED) & 0x80u) { y = 4u; }
    R(0x00) = RD(p + y);
    R(0x01) = RD(p + y + 1u);
    R(0x11) = 0u;
    J(mm6_l_probe(m, r));
    if (R(0x11) & 1u) {
        R(O_T5 + r->x) = 0u;
        J(mm6_snap_left(m));
        J(mm6_l_move0(m, r));
    }
    y = R(0x07);
    R(0x00) = RD(p + y);
    R(0x01) = RD(p + y + 1u);
    R(0x11) = 0u;
    J(mm6_l_probe(m, r));
    if (!(R(0x11) & 1u)) {
        y = (uint8_t)(R(0x07) + 2u);
        R(0x00) = RD(p + y);
        R(0x01) = RD(p + y + 1u);
        R(0x11) = 0u;
        J(mm6_l_probe(m, r));
        if (!(R(0x11) & 1u)) { return; }
    }
    J(mm6_snap_up(m));
    J(mm6_l_move0(m, r));
    R(O_T3 + r->x) = 0u;
}

/* $3B92A9: a frame of the item (dropped: 240 frames, then blinking 30),
 * its fall; the yield ($E468) or gone. */
static int item_frame(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    if (R(O_LIST + x) & 0x80u) {
        if (--R(O_T0 + x) == 0u) {
            ++R(O_T0 + x);
            if (--R(O_T1 + x) == 0u) { return MM6_OBJ_DELETE; }
            R(O_FLAGS + x) = (uint8_t)((R(O_FLAGS + x) & 0xFEu) | (R(O_T1 + x) & 1u));
        }
        R(0xED) = R(O_T5 + x);
        R(0xEB) = 0u;
        J(item_fall(m, r));
        if (R(0x11) & 1u) { R(O_T5 + r->x) = 0u; }
    } else {
        if ((R(0xF3) & 7u) == 0u) {
            R(0x11) = 0u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            J(mm6_l_probe(m, r));
            if (!(R(0x11) & 1u)) { R(O_FLAGS + x) &= 0xFEu; }
        }
        R(O_Y + x) = (uint8_t)(R(0x067A) + R(O_Y + x));
    }
    r->x = R(0x8F);
    if (mm6_l_offscreen(m, r)) { return MM6_OBJ_DELETE; }
    return MM6_OBJ_YIELD;
}

/* (The fills wait in thread 0, the game held: they never resume.) */
static int items(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint16_t start, loop, probes;
    int k;
    switch (pc) {
    case 0x9226: case 0x9234: start = 0x9226u; loop = 0x9229u; probes = 0x9397u; break;   /* $38: energy */
    case 0x93BD: case 0x93CB: start = 0x93BDu; loop = 0x93C0u; probes = 0x93A7u; break;   /* E-tank */
    case 0x93EA: case 0x93F8: start = 0x93EAu; loop = 0x93EDu; probes = 0x93A7u; break;   /* $39: energy, big */
    case 0x9416: case 0x9424: start = 0x9416u; loop = 0x9419u; probes = 0x93A7u; break;   /* $37: a 1-up */
    case 0x944B: case 0x9459: start = 0x944Bu; loop = 0x944Eu; probes = 0x9397u; break;   /* $49: weapon energy */
    case 0x9473: case 0x9481: start = 0x9473u; loop = 0x9476u; probes = 0x93A7u; break;   /* $4A: big */
    default:
        return MM6_OBJ_NONE;
    }
    if (pc == start) {
        J(k = item_start(m, r, start));
        if (k) { DELETE(); }
        r->x = x;
    }
    if (pc == start || R(O_HIT + x) == 0u) {
        R(0x08) = (uint8_t)probes;
        R(0x09) = (uint8_t)(probes >> 8);
        J(k = item_frame(m, r));
        if (k == MM6_OBJ_DELETE) { DELETE(); }
        YIELD(loop + 8u);
    }
    /* touched */
    switch (start) {
    case 0x9226:                                      /* two units */
        J(mm6_l_taken(m, r));
        J(k = fill(m, r, 0));
        if (k) { DELETE(); }
        J(k = fill(m, r, 0));
        DELETE();
    case 0x93BD:
        R(0xDC) = 0x2Fu;
        J(mm6_l_taken(m, r));
        if (R(0x06A1) != 9u) { ++R(0x06A1); }
        DELETE();
    case 0x93EA:
        J(mm6_l_taken(m, r));
        R(O_T0 + x) = 0x0Au;
        do {
            J(k = fill(m, r, 0));
            if (k) { DELETE(); }
        } while (--R(O_T0 + x) != 0u);
        DELETE();
    case 0x9416:
        J(mm6_l_taken(m, r));
        R(O_HIT + x) = 0u;
        R(0xDC) = 0x2Fu;
        {
            uint8_t a = (uint8_t)(R(0xA9) + 1u);
            if (a >= 0x0Au) { a = 9u; }
            R(0xA9) = a;
        }
        DELETE();
    case 0x944B:
        J(weapon_pick(m, r));
        J(mm6_l_taken(m, r));
        J(k = fill(m, r, 1));
        if (k) { DELETE(); }
        J(k = fill(m, r, 1));
        DELETE();
    case 0x9473:
    default:
        J(weapon_pick(m, r));
        J(mm6_l_taken(m, r));
        R(O_T0 + x) = 0x0Au;
        do {
            J(k = fill(m, r, 1));
            if (k) { DELETE(); }
        } while (--R(O_T0 + x) != 0u);
        DELETE();
    }
}

/* ---- the dispatch ---------------------------------------------------------------- */

static const Mm6CodeAt g_common[] = {
    { 0x30, 0x81C7, 0x81E3, explosion },
    { 0x3B, 0x9226, 0x9494, items },
    { 0x3F, 0xEB9D, 0xEB9D, carried },                /* R5 (any object's bank: the fixed one) */
};

/* Each stage's routines (R4's Plant Man's, R5's others), the weapons' and
 * the adaptors'. */
static const struct { const Mm6CodeAt *code; const unsigned *n; } g_lifts[] = {
    { mm6_plant_code, &mm6_plant_ncode },
    { mm6_blizzard_code, &mm6_blizzard_ncode },
    { mm6_centaur_code, &mm6_centaur_ncode },
    { mm6_flame_code, &mm6_flame_ncode },
    { mm6_yamato_code, &mm6_yamato_ncode },
    { mm6_tomahawk_code, &mm6_tomahawk_ncode },
    { mm6_knight_code, &mm6_knight_ncode },
    { mm6_wind_code, &mm6_wind_ncode },
    { mm6_weapons_code, &mm6_weapons_ncode },
    { mm6_adaptors_code, &mm6_adaptors_ncode },
    { mm6_castle_code, &mm6_castle_ncode },           /* (R6) */
};

typedef int (*Mm6ScreenFn)(Mm6Machine *, uint16_t, Mm6Regs *, uint16_t *);
typedef int (*Mm6ResumeFn)(Mm6Machine *, uint8_t, uint16_t, uint16_t *);
static const Mm6ScreenFn g_screens[] = {
    mm6_blizzard_screen, mm6_centaur_screen, mm6_flame_screen, mm6_yamato_screen,
    mm6_tomahawk_screen, mm6_knight_screen, mm6_wind_screen, mm6_castle_screen,
};
static const Mm6ResumeFn g_resumes[] = {
    mm6_blizzard_resume, mm6_centaur_resume, mm6_flame_resume, mm6_yamato_resume,
    mm6_tomahawk_resume, mm6_knight_resume, mm6_wind_resume, mm6_castle_resume,
};

int mm6_stage_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    unsigned i;
    int k = -1;
    for (i = 0u; i < sizeof g_screens / sizeof g_screens[0] && k < 0; ++i) { k = g_screens[i](m, a, r, next); }
    return k;
}

int mm6_stage_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    unsigned i;
    int k = -1;
    for (i = 0u; i < sizeof g_resumes / sizeof g_resumes[0] && k < 0; ++i) { k = g_resumes[i](m, x, pc, next); }
    return k;
}

int mm6_enemy_code(Mm6Machine *m, uint8_t x, uint32_t pc, uint16_t *next, uint8_t *a)
{
    uint8_t bank = (uint8_t)(pc >> 16);
    uint16_t p = (uint16_t)pc;
    Mm6Co co;
    Mm6Regs r;
    unsigned i, t;
    int k = MM6_OBJ_NONE;
    co.next = 0u;
    if (p >= 0xE000u) { bank = 0x3Fu; }               /* (R5: the fixed bank's, whatever the pair) */
    r.x = x;
    r.a = (uint8_t)(p >> 8);
    r.y = (uint8_t)(R(O_TYPE + x) != 0u ? R(0x0441u + x) + 1u : 0u);
    for (i = 0u; i < sizeof g_common / sizeof g_common[0] && k == MM6_OBJ_NONE; ++i) {
        if (g_common[i].bank == bank && p >= g_common[i].lo && p <= g_common[i].hi) {
            k = g_common[i].fn(m, x, p, &co, &r);
        }
    }
    for (i = 0u; i < mm6_boss_ncode && k == MM6_OBJ_NONE; ++i) {
        if (mm6_boss_code[i].bank == bank && p >= mm6_boss_code[i].lo && p <= mm6_boss_code[i].hi) {
            k = mm6_boss_code[i].fn(m, x, p, &co, &r);
        }
    }
    for (t = 0u; t < sizeof g_lifts / sizeof g_lifts[0] && k == MM6_OBJ_NONE; ++t) {
        const Mm6CodeAt *c = g_lifts[t].code;
        for (i = 0u; i < *g_lifts[t].n && k == MM6_OBJ_NONE; ++i) {
            if (c[i].bank == bank && p >= c[i].lo && p <= c[i].hi) {
                k = c[i].fn(m, x, p, &co, &r);
            }
        }
    }
    if (g_carried) {                                  /* (R5: $EB87's yield) */
        g_carried = 0;
        if (k == MM6_OBJ_YIELD) { co.next = 0xEB9Du; m->obj_a = 0xEBu; }
    }
    if (k == MM6_OBJ_YIELD) { *next = co.next; }
    *a = m->obj_a;
    return k;
}
