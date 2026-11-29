/* mm6_enemies_tomahawk.c -- Tomahawk Man's stage ($51 = 5; docs/MM456_PORT_PLAN.md,
 * R5): its enemies, its screen routines (bank $39) and its boss, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"

/* ---- type $6C (bank $29 $8918): the thrower -- faces Mega Man, makes its
 * missile ($6D) at its hand (offset $37) and holds it $0C frames, falling
 * to the floor; then waits while it flies ------------------------------------ */
static int thrower(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8918:
            J(mm6_l_init(m, r, 0x8918u));
            YH(0x891Bu, mm6_y_e9d3(m, r));
        case 0x891E:
            YH(0x891Eu, mm6_y_e9d3(m, r));
        case 0x8921:
            J(mm6_l_face(m, r));
            r->y = 0x2Du;
            J(mm6_l_anim(m, r));
            R(O_T1 + x) = 0x0Cu;
            r->y = 0x6Du;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x891Eu; continue; }
            r->y = R(0x8F);
            r->a = r->x;
            R(O_T0 + r->y) = r->a;
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            r->a = 0x37u;
            J(mm6_l_place(m, r, 0));
            /* fall through */
        case 0x8946:
            YH(0x8946u, mm6_y_e9d3(m, r));
        case 0x8949:
            r->y = R(O_T0 + x);
            r->a = R(O_TYPE + r->y);
            if (r->a == 0u) { pc = 0x8921u; continue; }
            YH(0x8951u, mm6_y_e9d3(m, r));
        case 0x8954:
            r->y = R(O_T0 + x);
            r->a = R(O_TYPE + r->y);
            if (r->a == 0u) { pc = 0x8921u; continue; }
            R(0x08) = 0xA1u;
            R(0x09) = 0x89u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (--R(O_T1 + x) != 0u) { pc = 0x8946u; continue; }
            r->y = 0x2Cu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8977:
            YH(0x8977u, mm6_y_e9d3(m, r));
        case 0x897A:
            r->y = R(O_T0 + x);
            r->a = R(O_TYPE + r->y);
            if (r->a == 0u) { pc = 0x8921u; continue; }
            YH(0x8982u, mm6_y_e9d3(m, r));
        case 0x8985:
            R(0x08) = 0xA1u;
            R(0x09) = 0x89u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            r->y = R(O_T0 + x);
            r->a = R(O_TYPE + r->y);
            if (r->a != 0u) { pc = 0x8977u; continue; }
            pc = 0x8921u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $6D (bank $29 $89B7): its missile -- sound $44, flies at its
 * angle (speeds $0B) --------------------------------------------------------------- */
static int missile(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    for (;;) {
        switch (pc) {
        case 0x89B7:
            J(mm6_l_init(m, r, 0x89B7u));
            R(0xDC) = 0x44u;
            J(mm6_l_flip(m, r));
            /* fall through */
        case 0x89C1:
            YH(0x89C1u, mm6_y_ea6a(m, r));
        case 0x89C4:
            r->y = 0x0Bu;
            J(mm6_l_speed_move(m, r));
            pc = 0x89C1u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- $308326: the dome's yield -- off the screen: gone ($E456); its flash
 * ($0624: the stage's palette $069E back at 1, else $12 -- $BB off Tomahawk
 * Man's stage -- each frame it counts down); a hit: sound $35, 5 frames of
 * flash, the damage taken; dead: its Metall ($15, when out) an explosion
 * ($17), the palette back, the screen routine's wait over ($05C7 = 0: slot
 * $16's timer) and gone; else the hit cleared, JMP $E468 ---------------------- */
static int dome_yield(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = R(0x8F), a;
    r->x = x;
    if (mm6_l_offscreen(m, r)) { DELETE(); }
    a = R(0x0624u + x);
    if (a != 0u) {
        if (a == 1u) {
            J(mm6_palette(m, R(0x069E), r->x, r->y));
            --R(0x0624u + x);
        } else {
            J(mm6_palette(m, R(0x51) == 5u ? 0x12u : 0xBBu, r->x, r->y));
            --R(0x0624u + x);
        }
    }
    a = R(O_HIT + x);
    if (a != 0u) {
        R(0x00) = (uint8_t)(a & 0x0Fu);
        R(0xDC) = 0x35u;
        R(0x0624u + x) = 5u;
        a = (uint8_t)(R(O_HP + x) - R(0x00));
        R(O_HP + x) = a;
        if (a & 0x80u) {
            if (R(O_T2 + x) != 0u && R(O_T1 + x) != 0u) {
                r->x = R(O_T1 + x);
                if (R(O_TYPE + r->x) == 0x15u) {
                    r->y = 0x17u;
                    mm6_l_spawn_far(m, r, 0x838Bu);
                }
            }
            r->x = R(0x8F);
            J(mm6_palette(m, R(0x069E), r->x, r->y));
            R(0x05C7) = 0u;
            DELETE();
        }
    }
    R(O_HIT + x) = 0u;
    return MM6_OBJ_YIELD;
}

/* ---- type $4F (bank $30 $8412): the dome (off Tomahawk Man's stage the
 * boss's bar too: $037F = $24, $46 + 1) -- its lid ($79) at offset $47;
 * $3C frames, opens ($55, $20 frames, $56), lets out a Metall ($15) and
 * waits while it lives; $5A frames, again ------------------------------------ */
static int dome(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8412:
            J(mm6_l_init(m, r, 0x8412u));
            if (R(0x51) != 5u) {
                R(0x037F) = 0x24u;
                ++R(0x46);
            }
            /* fall through */
        case 0x8422:
            YH(0x8422u, dome_yield(m, r));
        case 0x8425:
            r->y = 0x79u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x8422u; continue; }
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = 0x47u;
            J(mm6_l_place(m, r, 2));
            r->x = R(0x8F);
            R(0x0624u + x) = 0u;
            R(O_T2 + x) = 0u;
            R(O_T0 + x) = 0x3Cu;
            /* fall through */
        case 0x8448:
            YH(0x8448u, dome_yield(m, r));
        case 0x844B:
            if (--R(O_T0 + x) != 0u) { pc = 0x8448u; continue; }
            r->y = 0x55u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x845A:
            YH(0x845Au, dome_yield(m, r));
        case 0x845D:
            if (--R(O_T0 + x) != 0u) { pc = 0x845Au; continue; }
            r->y = 0x56u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8467:
            YH(0x8467u, dome_yield(m, r));
        case 0x846A:
            r->y = 0x15u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x8467u; continue; }
            r->y = R(0x8F);
            r->a = r->x;
            R(O_T1 + r->y) = r->a;
            r->a = 0u;
            J(mm6_l_place(m, r, 2));
            r->x = R(0x8F);
            R(O_T2 + x) = 1u;
            /* fall through */
        case 0x8483:
            YH(0x8483u, dome_yield(m, r));
        case 0x8486:
            r->y = R(O_T1 + x);
            r->a = R(O_HP + r->y);
            if (!(r->a & 0x80u)) { pc = 0x8483u; continue; }
            R(O_T0 + x) = 0x5Au;
            pc = 0x8448u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $79 (bank $30 $83B0): the dome's lid -- gone with the dome
 * (slot T0's energy spent) ------------------------------------------------------- */
static int lid(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x83B0:
            J(mm6_l_init(m, r, 0x83B0u));
            R(O_FLAGS + x) = 1u;
            /* fall through */
        case 0x83B8:
            YIELD(0x83B8u);
        case 0x83BB:
            r->y = R(O_T0 + x);
            r->a = R(O_HP + r->y);
            if (!(r->a & 0x80u)) { pc = 0x83B8u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $308681: three shots ($14, speed table 6) from its hand (offset $060D,
 * mirrored by its angle, now 0 or 1: $86E5/$86E7/$86E9 their angles). */
static void metall_shots(Mm6Machine *m, Mm6Regs *r)
{
    unsigned i;
    uint8_t x = r->x;
    R(O_ANGLE + x) = (uint8_t)(R(O_ANGLE + x) >> 3);
    for (i = 0u; i < 3u; ++i) {
        int c;
        r->y = 0x14u;
        J(c = mm6_l_new(m, r));
        if (c) { return; }
        R(O_T1 + r->x) = 6u;
        r->y = R(0x8F);
        r->a = R(0x060Du + r->y);
        J(mm6_l_place(m, r, 1));
        r->a = R(O_ANGLE + r->y);
        r->y = r->a;
        r->a = RD(0x86E5u + 2u * i + r->y);
        R(O_ANGLE + r->x) = r->a;
    }
}

/* ---- type $15 (bank $30 $849D): the dome's Metall -- falls out, hides
 * ($52, $2C frames), then by $CC54's pick ($84EA) walks at Mega Man
 * ($8508: $10 frames, $53; shots when he is ahead; $3C frames of steps
 * while the floor ahead holds, $8500) or jumps ($857E: shots, $58/$FD); hides
 * again after a jump when the walk is off ($0624 = 0) ------------------------------ */
static int metall(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x849D:
            J(mm6_l_init(m, r, 0x849Du));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x84A3:
            YH(0x84A3u, mm6_y_ea95(m, r));
        case 0x84A6:
            R(0x08) = 0xF0u;
            R(0x09) = 0x84u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x11) == 0u) { pc = 0x84A3u; continue; }
            r->y = 0x52u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x2Cu;
            /* fall through */
        case 0x84C5:
            YH(0x84C5u, mm6_y_ea95(m, r));
        case 0x84C8:
            if (--R(O_T0 + x) != 0u) { pc = 0x84C5u; continue; }
            R(0x08) = 0xEAu;
            R(0x09) = 0x84u;
            J(mm6_l_pick(m, r));
            R(0x00) = RD(0x84ECu + r->y);
            R(0x01) = RD(0x84EEu + r->y);
            R(O_DMG + x) = 0x13u;
            pc = (uint16_t)(R(0x00) | (R(0x01) << 8));   /* JMP ($0000) */
            if (pc == 0x8508u) {
                R(O_T0 + x) = 0x10u;
                pc = 0x850Du;
                continue;
            }
            if (pc == 0x857Eu) { continue; }
            mm6_fault(m, 0x300000u | pc);
            DELETE();
        case 0x850D:
            YH(0x850Du, mm6_y_e9d3(m, r));
        case 0x8510:
            if (--R(O_T0 + x) != 0u) { pc = 0x850Du; continue; }
            r->y = 0x53u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x851A:                                  /* (not a resume point) */
            R(0x060Du + x) = 0x0Fu;
            R(0x0624u + x) = 1u;
            R(O_T0 + x) = 0x3Cu;
            r->y = 0u;                                /* JSR $E5B6 */
            J(mm6_l_side(m, r));
            r->a = R(0x11);
            if (r->a == R(O_ANGLE + x)) {
                R(O_T1 + x) = r->a;
                J(metall_shots(m, r));
                r->x = R(0x8F);
                r->a = R(O_T1 + x);
            }
            R(O_ANGLE + x) = r->a;
            J(mm6_l_flip(m, r));
            /* fall through */
        case 0x8544:
            YH(0x8544u, mm6_y_e9d3(m, r));
        case 0x8547:
            r->y = 4u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0xF0u;
            R(0x09) = 0x84u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            r->a = (uint8_t)(R(O_ANGLE + x) >> 3);
            r->y = r->a;
            r->a = R(O_T3 + x);
            if (r->a != 0u) { pc = 0x85C2u; continue; }
            R(0x00) = RD(0x8500u + r->y);
            R(0x11) = 0u;
            R(0x01) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) & 1u) { pc = 0x85B3u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x8544u; continue; }
            pc = 0x851Au;
            continue;
        case 0x857E:                                  /* (not a resume point) */
            R(O_DMG + x) = 0x13u;
            R(0x060Du + x) = 0x10u;
            /* fall through */
        case 0x8588:
            YH(0x8588u, mm6_y_e9d3(m, r));
        case 0x858B:
            if (--R(0x060Du + x) != 0u) { pc = 0x8588u; continue; }
            R(0x060Du + x) = 0x14u;
            R(0x0624u + x) = 0u;
            r->y = 0u;                                /* JSR $E5B6 */
            J(mm6_l_side(m, r));
            r->a = R(0x11);
            R(O_T1 + x) = r->a;
            R(O_ANGLE + x) = r->a;
            J(mm6_l_flip(m, r));
            J(metall_shots(m, r));
            r->x = R(0x8F);
            r->a = R(O_T1 + x);
            R(O_ANGLE + x) = r->a;
            /* fall through */
        case 0x85B3:                                  /* (not a resume point) */
            r->y = 0x51u;
            J(mm6_l_anim(m, r));
            R(O_T2 + x) = 0x58u;
            R(O_T3 + x) = 0xFDu;
            /* fall through */
        case 0x85C2:
            YH(0x85C2u, mm6_y_e9d3(m, r));
        case 0x85C5:
            r->y = 4u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0xF0u;
            R(0x09) = 0x84u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) & 1u) { J(mm6_l_about(m, r)); }
            if (!(R(0x11) & 1u)) { pc = 0x85C2u; continue; }
            if (R(0x0624u + x) != 0u) {
                r->y = 0x53u;
                J(mm6_l_anim(m, r));
                pc = 0x8544u;
                continue;
            }
            R(O_DMG + x) = 0x63u;
            r->y = 0x52u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x2Cu;
            /* fall through */
        case 0x8600:
            YH(0x8600u, mm6_y_ea95(m, r));
        case 0x8603:
            if (--R(O_T0 + x) != 0u) { pc = 0x8600u; continue; }
            pc = 0x857Eu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $66 (bank $29 $8672): the rider -- with its mount ($64),
 * faces Mega Man and flies at him ($14 frames at a time, speeds 4); within
 * $10 of him (and at or above him, no bomb of its out) drops a bomb ($A4)
 * from offset 3: $38, $10 frames, $37 ---------------------------------------------- */
static int rider(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8672:
            J(mm6_l_init(m, r, 0x8672u));
            R(0x0624u + x) = 0u;
            r->y = 0x64u;
            J(c = mm6_l_new(m, r));
            if (c) { DELETE(); }
            r->a = R(0x8F);
            R(O_T0 + r->x) = r->a;
            r->x = r->a;
            /* fall through */
        case 0x8687:                                  /* (not a resume point) */
            J(mm6_l_face(m, r));
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x868F:
            YH(0x868Fu, mm6_y_e9d3(m, r));
        case 0x8692:
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            R(0x00) = 0x10u;
            R(0x01) = 0u;
            r->y = 0u;                                /* JSR $EDA8 */
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) {
                if (--R(O_T0 + x) != 0u) { pc = 0x868Fu; continue; }
                pc = 0x8687u;
                continue;
            }
            r->a = R(0x0624u + x);
            if (r->a != 0u) {
                r->y = r->a;
                r->a = R(O_TYPE + r->y);
                if (r->a == 0xA4u) { pc = 0x868Fu; continue; }
                r->a = R(O_Y);
                if (r->a < R(O_Y + x)) { pc = 0x868Fu; continue; }
            }
            /* fall through */
        case 0x86C2:
            YH(0x86C2u, mm6_y_e9d3(m, r));
        case 0x86C5:
            r->y = 0x38u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x10u;
            r->y = 0xA4u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x86C2u; continue; }
            r->y = R(0x8F);
            r->a = r->x;
            R(0x0624u + r->y) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            /* fall through */
        case 0x86E1:
            YH(0x86E1u, mm6_y_e9d3(m, r));
        case 0x86E4:
            if (--R(O_T0 + x) != 0u) { pc = 0x86E1u; continue; }
            r->y = 0x37u;
            J(mm6_l_anim(m, r));
            pc = 0x8687u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $64 (bank $29 $86FA): the rider's mount -- kept at offset 3
 * of its rider, its angle, gone with it ----------------------------------------- */
static int mount(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x86FA:
            J(mm6_l_init(m, r, 0x86FAu));
            /* fall through */
        case 0x8716:
            r->y = R(O_T0 + x);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->a = R(O_HP + r->y);
            if (r->a & 0x80u) { DELETE(); }
            r->a = R(O_ANGLE + r->y);
            R(O_ANGLE + x) = r->a;
            J(mm6_l_flip(m, r));
            YH(0x8713u, mm6_y_ea6a(m, r));
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A4 (bank $29 $8722): the rider's bomb -- falls (angle 8,
 * speeds 0) ------------------------------------------------------------------------ */
static int rider_bomb(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8722:
            J(mm6_l_init(m, r, 0x8722u));
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x872A:
            YH(0x872Au, mm6_y_ea6a(m, r));
        case 0x872D:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x872Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Tomahawk Man (type $9F: bank $31 $938C; slot 8) ============================ */

/* The slot's code from `pc` on (a JMP into another routine's). */
static int go_code(Mm6Machine *m, uint8_t x, Mm6Co *co, uint32_t pc)
{
    uint16_t nx = 0u;
    uint8_t a = 0u;
    int k = mm6_enemy_code(m, x, pc, &nx, &a);
    co->next = nx;
    m->obj_a = a;
    return k;
}

/* JSR $31997D at `site`: his hits; knocked back: $319B24 (on at $3193D0). */
#define BH(site) do { int k_; J(k_ = mm6_boss_hit(m, r)); \
        if (k_ == MM6_BOSS_KNOCK) { return go_code(m, x, co, 0x319B24u); } \
        if (k_ != MM6_OBJ_YIELD) { m->obj_a = 0xFFu; return k_; } YIELD(site); } while (0)

/* $319C2B: |Mega Man's X - his| in $062C. */
static void tm_dist(Mm6Machine *m)
{
    uint8_t a = (uint8_t)(R(0x0486) - R(0x048E));
    if (R(0x0486) < R(0x048E)) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    R(0x062C) = a;
}

/* $319AC5: kept off the left wall ($20: $12 = 1). */
static void tm_wall(Mm6Machine *m, Mm6Regs *r)
{
    r->a = R(0x048E);
    if (r->a >= 0x20u) { return; }
    R(0x12) = 1u;
    r->a = 0x20u;
    R(0x048E) = 0x20u;
}

/* The next move ($3193BC on): Y the pick, $05B9 the last, $05D0 its run;
 * the move's address ($9571/$9574). */
static uint16_t tm_move(Mm6Machine *m, Mm6Regs *r)
{
    R(0x05B9) = r->y;
    ++R(0x05D0);
    R(0x08) = RD(0x9571u + r->y);
    R(0x09) = RD(0x9574u + r->y);
    return (uint16_t)(R(0x08) | (R(0x09) << 8));
}

/* Tomahawk Man: by the pick of $956E (a move three times running at most:
 * the next then) the jump at Mega Man ($93E7: his distance, one of three
 * arcs by $9577, the speeds $05E7/$05FE from $CC70; the landing's sound
 * $4C), the tomahawk ($94AD: $B0 from offset 3, stood till it is gone) or
 * the feathers ($9501: three $B1 at $957D's offsets, their speeds $957A,
 * stood till all three are gone, $0615 = 3); then $062C frames stood
 * facing him ($93D0). */
static int tomahawk_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x938C:
            J(mm6_l_init(m, r, 0x938Cu));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x9392:                                  /* (not a resume point) */
            BH(0x9392u);
        case 0x9395:
            R(0x08) = 0x6Eu;
            R(0x09) = 0x95u;
            J(mm6_l_pick(m, r));
            r->a = r->y;
            if (r->a == R(0x05B9)) {
                if (R(O_T1 + x) < 2u) { pc = tm_move(m, r); continue; }
                r->y = (uint8_t)(R(0x05B9) + 1u);
                if (r->y == 3u) { r->y = 0u; }
            }
            R(0x05D0) = 0u;
            pc = tm_move(m, r);                       /* JMP ($0008) */
            continue;
        case 0x93D0:                                  /* (not a resume point) stood $062C frames */
            R(0x063E) = 8u;
            r->y = 0x2Eu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x93DA:
            BH(0x93DAu);
        case 0x93DD:
            J(mm6_l_face(m, r));
            if (--R(0x062C) != 0u) { pc = 0x93DAu; continue; }
            pc = 0x9392u;
            continue;
        case 0x93E7:                                  /* (not a resume point) the jump */
            BH(0x93E7u);
        case 0x93EA: {
            uint8_t c1;
            ++R(0x0641);
            R(0x063E) = 1u;
            r->y = 0x31u;
            J(mm6_l_anim(m, r));
            J(tm_dist(m));
            R(0x08) = 0x77u;
            R(0x09) = 0x95u;
            J(mm6_l_pick(m, r));
            R(0x00) = 0u;
            R(0x01) = R(0x062C);
            if (r->y == 0u) {
                unsigned s = (unsigned)R(0x01) + 0x30u;
                R(0x01) = (uint8_t)s;
                if (s > 0xFFu) { R(0x01) = 0xE0u; }
            } else if (r->y != 1u) {
                c1 = (uint8_t)(R(0x01) & 1u);         /* $319C3C */
                R(0x01) >>= 1;
                R(0x00) = (uint8_t)((R(0x00) >> 1) | (c1 << 7));
            }
            c1 = (uint8_t)(R(0x01) & 1u);             /* $31942B */
            R(0x01) >>= 1;
            R(0x00) = (uint8_t)((R(0x00) >> 1) | (c1 << 7));
            R(0x062C) = R(0x01);
            R(0x02) = 0u;
            R(0x03) = 6u;
            J(mm6_l_divide(m, r));
            c1 = (uint8_t)(R(0x05) & 1u);
            R(0x05) >>= 1;
            R(0x04) = (uint8_t)((R(0x04) >> 1) | (c1 << 7));
            R(0x05) &= 5u;
            R(0x05FE) = (uint8_t)(R(0x05) ^ 0xFFu);
            R(0x05E7) = (uint8_t)(R(0x04) ^ 0xFFu);
            if (++R(0x05E7) == 0u) { ++R(0x05FE); }
            R(0x05E7) |= 1u;
        }
            /* fall through */
        case 0x9467:
            BH(0x9467u);
        case 0x946A:
            r->y = 0u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0xF2u;
            R(0x09) = 0x9Bu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            J(tm_wall(m, r));
            if (R(0x12) != 0u) { J(mm6_l_about(m, r)); }
            if (!(R(0x11) & 1u)) { pc = 0x9467u; continue; }
            R(0xDC) = 0x4Cu;
            r->y = 0x32u;
            J(mm6_l_anim(m, r));
            R(0x0615) = 4u;
            /* fall through */
        case 0x9498:
            BH(0x9498u);
        case 0x949B:
            if (--R(0x0615) != 0u) { pc = 0x9498u; continue; }
            R(0x0641) = 0u;
            R(0x062C) = 0x1Eu;
            pc = 0x93D0u;
            continue;
        case 0x94AD:                                  /* (not a resume point) the tomahawk */
            R(0x063E) = 8u;
            r->y = 0x2Fu;
            J(mm6_l_anim(m, r));
            R(0x062C) = 0x0Cu;
            /* fall through */
        case 0x94BC:
            BH(0x94BCu);
        case 0x94BF:
            if (--R(0x062C) != 0u) { pc = 0x94BCu; continue; }
            r->y = 0xB0u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                R(O_ANGLE + r->x) = R(0x03D6);
                r->a = r->x;
                R(0x0615) = r->a;
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
            }
            R(0x062C) = 0x20u;
            /* fall through */
        case 0x94E1:
            BH(0x94E1u);
        case 0x94E4:
            if (--R(0x062C) != 0u) { pc = 0x94E1u; continue; }
            r->y = 0x2Eu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x94EE:
            BH(0x94EEu);
        case 0x94F1:
            r->y = R(0x0615);
            if (R(O_TYPE + r->y) != 0u) { pc = 0x94EEu; continue; }
            R(0x062C) = 0x1Eu;
            pc = 0x93D0u;
            continue;
        case 0x9501:                                  /* (not a resume point) the feathers */
            R(0x063E) = 8u;
            r->y = 0x30u;
            J(mm6_l_anim(m, r));
            R(0x062C) = 0x0Cu;
            /* fall through */
        case 0x9510:
            BH(0x9510u);
        case 0x9513:
            if (--R(0x062C) != 0u) { pc = 0x9510u; continue; }
            R(0x062C) = 2u;
            /* fall through */
        case 0x951D:                                  /* (not a resume point) */
            BH(0x951Du);
        case 0x9520:
            for (;;) {
                r->y = 0xB1u;
                J(c = mm6_l_new(m, r));
                if (c) { break; }
                r->y = R(0x062C);
                R(O_T1 + r->x) = RD(0x957Au + r->y);
                R(O_ANGLE + r->x) = R(0x03D6);
                r->a = RD(0x957Du + r->y);
                r->y = R(0x8F);
                J(mm6_l_place(m, r, 0));
                if (--R(0x062C) & 0x80u) { break; }
            }
            if (c) { pc = 0x951Du; continue; }
            R(0x0615) = 0u;
            R(0x062C) = 0x20u;
            /* fall through */
        case 0x954D:
            BH(0x954Du);
        case 0x9550:
            if (--R(0x062C) != 0u) { pc = 0x954Du; continue; }
            r->x = R(0x8F);
            r->y = 0x2Eu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x955C:
            BH(0x955Cu);
        case 0x955F:
            if (R(0x0615) != 3u) { pc = 0x955Cu; continue; }
            R(0x062C) = 0x0Au;
            pc = 0x93D0u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $319C22: gone ($E456) when he is dead; the carry kept. */
#define TM_ALIVE() do { if (R(0x03ED) & 0x80u) { DELETE(); } } while (0)

/* ---- type $B0 (bank $31 $9586): his tomahawk -- sound $42; flies at its
 * angle (speeds 8), its fall slowed ($EEC9 by 1) ---------------------------------- */
static int tomahawk(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9586:
            J(mm6_l_init(m, r, 0x9586u));
            R(0x060Du + x) = 0u;
            R(0x0624u + x) = 0u;
            R(0xDC) = 0x42u;
            /* fall through */
        case 0x9595:
            YH(0x9595u, mm6_y_ea6a(m, r));
        case 0x9598:
            TM_ALIVE();
            r->y = 8u;
            J(mm6_l_speeds(m, r));
            r->y = 1u;
            J(mm6_l_decel_y(m, r));
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            pc = 0x9595u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $3182E5: off the screen or he dead: $0615 + 1, gone; else JMP $E468. */
static int feather_yield(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    if (mm6_l_offscreen(m, r) || (R(0x03ED) & 0x80u)) {
        ++R(0x0615);
        DELETE();
    }
    return MM6_OBJ_YIELD;
}

/* ---- type $B1 (bank $31 $95B1): a feather -- sound $42; flies at its
 * angle (speeds by its T1); counted out ($0615) when gone ---------------------------- */
static int feather(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x95B1:
            J(mm6_l_init(m, r, 0x95B1u));
            J(mm6_l_flip(m, r));
            R(0xDC) = 0x42u;
            /* fall through */
        case 0x95BB:
            YH(0x95BBu, feather_yield(m, r));
        case 0x95BE:
            TM_ALIVE();
            r->y = R(O_T1 + x);
            J(mm6_l_speed_move(m, r));
            pc = 0x95BBu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

const Mm6CodeAt mm6_tomahawk_code[] = {
    { 0x29, 0x8918, 0x899E, thrower },
    { 0x29, 0x89B7, 0x89C9, missile },
    { 0x30, 0x8412, 0x8494, dome },
    { 0x30, 0x83B0, 0x83C3, lid },
    { 0x30, 0x849D, 0x8608, metall },
    { 0x29, 0x8672, 0x86EE, rider },
    { 0x29, 0x86FA, 0x8719, mount },
    { 0x29, 0x8722, 0x8732, rider_bomb },
    { 0x31, 0x938C, 0x956B, tomahawk_man },
    { 0x31, 0x9586, 0x95A8, tomahawk },
    { 0x31, 0x95B1, 0x95C7, feather },
};
const unsigned mm6_tomahawk_ncode = sizeof mm6_tomahawk_code / sizeof mm6_tomahawk_code[0];

/* Its screen routines (bank $39, by JSR $E482 from the screen object):
 * -1 none of its; else as mm6_stage_screen's contract. */
int mm6_tomahawk_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    switch (a) {
    case 0x8611:                                      /* $398611: the platforms' ride ($7F from ($90, $40)) */
        R(0x05DE) = 0x0Cu;
        R(0x05F5) = 0x98u;
        /* fall through */
    case 0x861B:
        R(0x05C7) = 1u;
        *next = 0x8623u;                              /* JSR $E468 at $398620 */
        return 1;
    case 0x85D8:                                      /* $3985D8: once ($F4): thread 6, the split ($1F, $0E), palette $95, the checkpoint at screen $0A */
        r->a = R(0xF4);
        if (r->a != 0u) { return 0; }
        r->x = 6u;
        J(mm6_thread_create(m, 6u));
        R(0x0672) = 0x1Fu;
        R(0x0677) = 0x0Eu;
        R(0xF4) = 1u;
        R(0x069E) = 0x95u;
        r->a = 0x0Au;                                 /* JSR $398416 */
        if (R(0x57) == 0x0Au) {
            R(0x0684) = 0x0Au;
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            r->a = R(0x069E);
        }
        return 0;
    case 0x8937:                                      /* $398937: thread 6 */
        r->x = 6u;
        J(mm6_thread_create(m, 6u));
        r->y = RD(0xC632u + 6u);
        r->a = RD(0xC683u + 6u);
        return 0;
    case 0x8942:                                      /* $398942: CHR sets $4A and $D7 ($064F), palette $F6; thread $0A */
        J(mm6_chr(m, 0x4Au, r->x));
        R(0x064F) = 0xD7u;
        J(mm6_chr(m, 0xD7u, r->x));
        J(mm6_palette(m, 0xF6u, r->x, r->y));
        r->x = 0x0Au;                                 /* JMP $398810 */
        J(mm6_thread_create(m, 0x0Au));
        r->y = RD(0xC632u + 0x0Au);
        r->a = RD(0xC683u + 0x0Au);
        return 0;
    case 0x867F:                                      /* $39867F: an exit taken: thread 6 started ($C5C7) */
        if (!m->screen_c) { return 0; }
        r->x = 6u;
        J(mm6_thread_create(m, 6u));
        r->y = RD(0xC632u + 6u);
        r->a = RD(0xC683u + 6u);
        return 0;
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * its; else as mm6_stage_resume's contract. */
int mm6_tomahawk_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    Mm6Regs r;
    int c;
    r.x = x;
    r.a = 0u;
    r.y = (uint8_t)(R(0x0441u + x) + 1u);             /* (Y as the object resumed: its bank + 1) */
    switch (pc) {
    case 0x8623:                                      /* $398623: its timer ($05B1) out */
        if (R(O_T0 + x) != 0u) { *next = 0x8623u; return 1; }
        /* fall through */
    case 0x8632:                                      /* $398628: a platform ($7F) made when a slot is free */
        r.y = 0x7Fu;
        J(c = mm6_l_new(m, &r));
        if (c) { *next = 0x8632u; return 1; }        /* (JSR $E468 at $39862F) */
        x = r.x;
        R(O_T0 + x) = R(0x05DE);
        R(O_T1 + x) = R(0x05F5);
        R(O_X + x) = 0x90u;
        R(O_Y + x) = 0x40u;
        R(0x05C7) = x;
        *next = 0x8651u;                              /* JSR $E468 at $39864E */
        return 1;
    case 0x8651:                                      /* $398651: until it is gone */
        x = R(0x05C7);
        if (R(O_TYPE + x) != 0u) { *next = 0x8651u; return 1; }
        *next = 0x865Cu;                              /* $398659 */
        return 1;
    case 0x865C:                                      /* $39865C: the text $05F5 + 1 */
        r.a = ++R(0x05F5);
        mm6_far(m, 0x8662u, &r);                     /* (it models its JSR) */
        *next = 0x8669u;                              /* $398666 */
        return 1;
    case 0x8669:                                      /* $398669: + 2, then $0682 = + 3; JMP $39827C */
        r.a = ++R(0x05F5);
        mm6_far(m, 0x866Fu, &r);                     /* (it models its JSR) */
        R(0x0682) = ++R(0x05F5);
        *next = 0x827Eu;
        return 0;
    default:
        return -1;
    }
}

