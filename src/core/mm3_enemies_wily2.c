/* mm3_enemies_wily2.c -- Wily's stages' objects, the second half
 * (docs/MM3_PORT_PLAN.md, N6): ids $E8-$FB in bank $12 (the wall of guns
 * and the plate it rides, the lifts, the holograms, the Wily machine's
 * stage), with $1F and $74 (banks $1C/$1D) and the children they make that
 * no other file has ($0B, $24, $50).  Labels are MM3's addresses
 * (tools/mm3_dis.py); `c` carries the 6502's carry into an ADC where the
 * ROM hands it one. */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- shared ----------------------------------------------------------------------------- */

static void by_dir1(Mm3Machine *m, uint8_t x)       /* x its way (bit 0) */
{
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
}

/* LFC63 and the carry it leaves: the last LFD11's (bit 0 of its quotient),
 * or, when that one had nothing to divide, the one before's. */
static int aim_c(Mm3Machine *m, uint8_t x)
{
    uint8_t s = (uint8_t)(R(z02) | R(0x03u)), n1, n2;
    int flat, c;
    mm3_aim(m, x);
    flat = R(0x0Bu) < R(0x0Au);
    n1 = flat ? R(0x0Au) : R(0x0Bu);
    n2 = flat ? R(0x0Bu) : R(0x0Au);
    c = !flat;                                        /* CMP $0A */
    if ((n1 | s) != 0u) { c = R(z02) & 1u; }
    if ((n2 | R(z02) | R(0x03u)) != 0u) { c = R(0x04u) & 1u; }
    return c;
}

/* LFB7B, and the Y it leaves when nothing hit: the caller's if Mega Man is
 * dying or teleporting ($30 $0E/$04), else 1 -- or, if shot slot 1 got as
 * far as LFBD2, x's box kind ($0480 & $1F). */
static int shot_hit_y(Mm3Machine *m, uint8_t x, uint8_t *y)
{
    uint8_t a;
    if (!mm3_shot_hit(m, x)) { *y = R(0x10u); return 0; }
    if (R(0x30u) == 0x0Eu || R(0x30u) == 0x04u) { return 1; }
    *y = 1u;
    a = R(O_ANIM + 1u);
    if ((R(O_FLAGS + 1u) & 0x80u) && (R(O_SPRITE + 1u) & 0x80u) && R(O_ID + 1u) != 0x0Fu &&
        a != 0x13u && a != 0xD7u && a != 0xD8u && a != 0xD9u &&
        (R(O_SPRITE + x) & 0x80u) && !(R(O_SPRITE + x) & 0x04u)) {
        *y = (uint8_t)(R(O_HIT + x) & 0x1Fu);
    }
    return 1;
}

/* LE11A: Break Man's shell in slot $0E, as he leaves */
static void break_shell(Mm3Machine *m)
{
    uint8_t y;
    R(0x030Eu) = 0x80u;
    R(0x058Eu) = 0x90u;
    R(0x032Eu) = 0xEBu;
    R(0x05CEu) = 0x67u;
    R(0x05EEu) = 0u;
    R(0x05AEu) = 0u;
    R(0x03EEu) = 0u;
    R(0xB3u) = 0u;
    R(0x038Eu) = R(0xF9u);
    y = R(0x6Cu);
    R(0x036Eu) = RD(0xDE72u + y);
    R(0x03CEu) = (uint8_t)(RD(0xDE86u + y) & 0xF0u);
    R(0x04CEu) = (uint8_t)(R(0x6Cu) + 0x18u);
    R(0x6Eu) |= RD(0xDEBFu + y);
    R(zchr_bank_data + 4u) = 0x0Cu;
    mm3_chr_bankswitch_update(m);
}

/* L1C_8006 (@82B8): the boss explodes (slots $10-$1F), the victory begins */
static void boss_explode(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    mm3_music_queue(m, 0xF2u, x);
    (void)mm3_sfx_queue(m, 0x17u, x);
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        mm3_spawn_child(m, x, y, (R(0x5Au) & 0x80u) ? 0x5Bu : 0x7Au);
        R(O_FLAGS + y) = 0x80u;
        R(O_SPRITE + y) = 0x90u;
        R(O_HIT + y) = 0u;
        R(O_ID + y) = 0x10u;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_VXSUB + y) = RD(0xD7E1u + y);
        R(O_VX + y) = RD(0xD7F1u + y);
        R(O_VYSUB + y) = RD(0xD801u + y);
        R(O_VY + y) = RD(0xD811u + y);
    }
    if (R(0x22u) == 0x03u) { R(zscreen_ycoord) = 0u; }
    R(0x0301u) = 0u;
    R(0x0302u) = 0u;
    R(0x0303u) = 0u;
    R(0x0520u) = 0u;
    if (R(0x22u) == 0x0Fu) {                          /* @8360 */
        if (R(0x30u) == 0x0Fu) { R(0x30u) = 0u; }
        R(0x030Fu) = 0x80u;
        R(0x058Fu) = 0x90u;
        R(0x036Fu) = R(O_X + x);
        R(0x038Fu) = R(O_XSCR + x);
        R(0x03CFu) = R(O_Y + x);
        R(0x03EFu) = 0u;
        R(0x05EFu) = 0u;
        R(0x05AFu) = 0u;
        R(0x048Fu) = 0u;
        R(0x04EFu) = 0u;
        R(0x044Fu) = 0u;
        R(0x046Fu) = 0u;
        R(0x050Fu) = 0u;
        R(0x05CFu) = 0xF9u;
        R(0x032Fu) = 0x64u;
        break_shell(m);
        return;
    }
    if (R(0x30u) == 0x0Eu) { return; }
    R(0x30u) = 0x0Cu;
    R(0x32u) = 0u;
    R(0x0500u) = 0u;
    R(0x0301u) = 0u;
    R(0x0302u) = 0u;
    R(0x0303u) = 0u;
    if (R(O_ANIM) != 0x01u) {
        R(O_ANIM) = 0x01u;
        R(O_FRAME) = 0u;
        R(O_TIMER) = 0u;
    }
}

/* ---- bank $0E: the text, through LFD8C/LFDA6 ------------------------------------------ */

static void text_letter(Mm3Machine *m)              /* L0E_A003's @A029 */
{
    uint16_t p = (uint16_t)(R(0xB7u) << 8 | R(0xB6u));
    uint8_t y = R(0xB8u), a;
    if (y == 0xFFu) { return; }
    a = RD(p + y);
    if (a == 0xFFu) { R(0xB8u) = 0xFFu; return; }
    if (a == 0xFEu) {
        ++y;
        R(0x0780u) = RD(p + y);
        ++y;
        R(0x0781u) = RD(p + y);
        ++y;
    }
    R(0x0783u) = RD(p + y);
    R(0xB8u) = (uint8_t)(y + 1u);
    R(0x0782u) = 0u;
    R(0x0784u) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
}

static void text_call(Mm3Machine *m, uint8_t x, int start)   /* LFD8C (start, text $B8) / LFDA6 */
{
    uint8_t f5 = R(zbank_data_2_undo);
    R(0x0Fu) = x;
    R(zbank_data_2_undo) = 0x0Eu;
    mm3_bankswitch(m);
    if (start) {                                      /* L0E_A006 */
        uint8_t k = R(0xB8u);
        uint16_t p;
        R(0xB6u) = RD(0xA0A5u + k);
        R(0xB7u) = RD(0xA0B3u + k);
        p = (uint16_t)(R(0xB7u) << 8 | R(0xB6u));
        R(0xB8u) = 0u;
        R(0x0780u) = RD(p);
        R(0x0781u) = RD(p + 1u);
        R(0xB8u) = 2u;
    } else {                                          /* L0E_A003 */
        ++R(0x0781u);
    }
    text_letter(m);
    R(zbank_data_2_undo) = f5;
    mm3_bankswitch(m);
}

/* ---- $E8 (L12_AE95): the gun wall -- shots, bombs; hurt enough, it bursts into $E9 ------ */

static void spawn_51(Mm3Machine *m, uint8_t x)      /* L12_AF76: $01 of them, back to back */
{
    uint8_t y, o;
    unsigned s;
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        R(O_DIR + y) = R(O_DIR + x);
        o = (uint8_t)(R(O_DIR + x) & 2u);
        s = (unsigned)R(O_X + x) + RD(0xAFCEu + o);
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0xAFCFu + o) + (s >> 8));
        R(O_X + y) = (uint8_t)s;
        R(O_Y + y) = R(O_Y + x);
        R(O_VXSUB + y) = 0x80u;
        R(O_VX + y) = 1u;
        mm3_spawn_child(m, x, y, 0x58u);
        R(O_ID + y) = 0x51u;
        R(O_HIT + y) = 0x8Bu;
        R(O_HP + y) = 0u;
        R(O_DIR + x) ^= 3u;
    } while (--R(z01) != 0u);
}

static void spawn_0c(Mm3Machine *m, uint8_t x)      /* L12_AFD2: a bomb, lobbed by his distance */
{
    uint8_t y, a, i;
    int c;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    mm3_spawn_child(m, x, y, 0x58u);
    R(O_HIT + y) = 0x8Bu;
    R(O_ID + y) = 0x0Cu;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x10u);
    R(O_YSCR + y) = R(O_YSCR + x);
    R(O_DIR + y) = R(O_DIR + x);
    a = mm3_dist_x(m, x, &c);
    R(z00) = x;
    for (i = 3u; i != 0u; --i) {
        if (a < RD(0xB02Fu + i)) { break; }
    }
    R(O_VXSUB + y) = RD(0xB033u + i);
    R(O_VX + y) = RD(0xB037u + i);
}

static void routine_e8(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if (R(O_T0 + x) != 0u) {
        --R(O_T0 + x);
    } else if (mm3_dist_x(m, x, &c) < 0x50u) {
        mm3_face(m, x);
        spawn_0c(m, x);
        R(O_T0 + x) = 0x1Fu;
        --R(O_T0 + x);
    }
    if (R(O_T2 + x) != 0u || mm3_dist_y(m, x, &c) < 0x30u) {   /* @AEAF */
        if (R(O_T1 + x) == 0u) {
            R(z01) = 2u;
            spawn_51(m, x);
            R(O_T1 + x) = 0x1Fu;
            if (++R(O_T2 + x) >= 3u) {
                R(O_T1 + x) = 0x79u;
                R(O_T2 + x) = 0u;
            }
        }
        --R(O_T1 + x);
    }
    if (R(O_HP + x) >= 0x0Fu) { return; }             /* @AEE3 */
    for (y = 0x17u; y != 0x07u; --y) {                /* the pieces: slots $08-$17 */
        mm3_spawn_child(m, x, y, (y >= 0x10u) ? 0x5Bu : 0x7Au);
        R(O_SPRITE + y) = 0x90u;
        R(O_HIT + y) = 0u;
        R(O_ID + y) = 0x10u;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_VXSUB + y) = RD(0xD7E9u + y);
        R(O_VX + y) = RD(0xD7F9u + y);
        R(O_VYSUB + y) = RD(0xD809u + y);
        R(O_VY + y) = RD(0xD819u + y);
    }
    R(0x30u) = 0x10u;
    R(O_FLAGS + x) = 0xC0u;
    R(zirq_xcoord_1) = 0u;
    R(zirq_xcoord_2) = 0u;
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 0u;
    R(O_T0 + x) = 0xB4u;
    R(O_T1 + x) = 0xF0u;
    R(O_T2 + x) = 2u;
    R(O_ID + x) = 0xE9u;
    R(O_SPRITE + x) |= 0x04u;
    R(O_HIT + x) &= 0xBFu;
    mm3_set_anim(m, x, 0x6Bu);
}

/* ---- $E9 (L12_B03B): the core behind it -- the split slides, $50 aimed; beaten, $EF ----- */

static void routine_e9(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    unsigned s;
    if (R(O_T0 + x) == 0u) {
        if (mm3_free_slot_y(m, &y)) { goto slide; }
        mm3_spawn_child(m, x, y, 0x77u);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x38u);
        R(O_HIT + y) = 0x80u;
        R(O_ID + y) = 0x50u;
        R(O_VXSUB + y) = 0u;
        R(z02) = 0u;
        R(O_VX + y) = 4u;
        R(0x03u) = 4u;
        R(0x0Fu) = y;
        R(0x0Eu) = x;
        mm3_aim(m, y);
        y = R(0x0Fu);
        x = R(0x0Eu);
        R(O_DIR + y) = R(0x0Cu);
        R(O_T0 + x) = 0xB5u;
    }
    --R(O_T0 + x);
slide:                                                /* @B091 */
    if (R(O_T1 + x) != 0u) {
        --R(O_T1 + x);
    } else if (!(R(O_T2 + x) & 1u)) {                 /* out, faster */
        s = (unsigned)R(zirq_xcoord_1) + R(O_VXSUB + x);
        R(zirq_xcoord_1) = (uint8_t)s;
        s = (unsigned)R(zirq_xcoord_2) + R(O_VX + x) + (s >> 8);
        R(zirq_xcoord_2) = (uint8_t)s;
        if ((uint8_t)s >= 0xA0u) {
            R(zirq_xcoord_2) = 0xA0u;
            R(O_VXSUB + x) = 0x80u;
            R(O_VX + x) = 1u;
            R(O_T2 + x) = 1u;
        } else {
            s = (unsigned)R(O_VXSUB + x) + 0x10u;
            R(O_VXSUB + x) = (uint8_t)s;
            R(O_VX + x) = (uint8_t)(R(O_VX + x) + (s >> 8));
            if (R(O_VX + x) == 3u) { R(O_VXSUB + x) = 0u; }
        }
    } else {                                          /* @B0E1: back */
        int b = R(zirq_xcoord_1) < R(O_VXSUB + x);
        R(zirq_xcoord_1) = (uint8_t)(R(zirq_xcoord_1) - R(O_VXSUB + x));
        s = (unsigned)R(zirq_xcoord_2) - R(O_VX + x) - (unsigned)b;
        R(zirq_xcoord_2) = (uint8_t)s;
        if (s > 0xFFu) {
            R(zirq_xcoord_1) = 0u;
            R(zirq_xcoord_2) = 0u;
            R(O_VXSUB + x) = 0u;
            R(O_VX + x) = 0u;
            R(O_T1 + x) = 0xF1u;
            R(O_T2 + x) = 2u;
            --R(O_T1 + x);
        }
    }
    (void)mm3_weapon_hit_body(m, x);                  /* @B10B */
    if (R(O_HP + x) != 0u) { return; }
    {
        int i;
        uint8_t a = 0u;
        R(zirq_xcoord_2) = 0u;
        R(zirq_nametable) = 0u;
        for (i = 0x0B; i >= 0; --i) {
            R(0x0604u + (unsigned)i) = 0x0Fu;
            R(0x0624u + (unsigned)i) = 0x0Fu;
        }
        R(zpalette_update_flag) = 0xFFu;
        y = 0u;
        do {
            a = RD(0xB167u + y);
            R(ascreen_ppu_address + y) = a;
            if (a == 0xFFu) { break; }
        } while (++y != 0u);
        R(zscreen_update_flag) = a;
    }
    R(0x0310u) = 0x80u;                               /* slot $10: the plate that falls ($EF) */
    R(0x0590u) = 0x90u;
    R(0x05D0u) = 0x6Du;
    R(0x05F0u) = 0u;
    R(0x05B0u) = 0u;
    R(0x0490u) = 0u;
    R(0x0330u) = 0xEFu;
    R(0x0450u) = 0xA3u;
    R(0x0470u) = 4u;
    R(zirq_xcoord_2) = 0u;
    R(zirq_nametable) = 0u;
}

/* ---- $EA (L12_B17B): a floor on the split -- carries him, crushes him ------------------ */

static void routine_ea(Mm3Machine *m, uint8_t x)
{
    uint8_t keep, a;
    if (!(R(O_SPRITE + x) & 0x04u) && R(0x30u) != 0x06u && R(0x30u) != 0x0Eu) {
        keep = R(O_Y);
        ++R(O_Y);
        if (!mm3_player_touch(m, x)) {
            R(0x37u) = R(0x041Fu);
            R(0x38u) = R(0x043Fu);
            R(0x36u) = R(0x055Fu);
        }
        R(O_Y) = keep;
        if (R(O_SPAWN + x) != 0x0Du && R(0x39u) == 0u && !mm3_player_touch(m, x)) {
            R(0x30u) = 0x0Eu;
        }
    }
    R(O_SPRITE + x) |= 0x04u;                         /* @B1BF */
    a = RD(0xB1C3u + x);                              /* (the ROM reads its own code here) */
    if (a >= R(zirq_xcoord_2)) { return; }
    R(O_X + x) = (uint8_t)(a - R(zirq_xcoord_2));
    R(O_SPRITE + x) &= 0xFBu;
}

/* ---- $EB (L12_B1DE): a ladder down -- Mega Man climbs to the next room ---------------- */

static void routine_eb(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t a;
    if (mm3_player_touch(m, x)) { return; }
    if (mm3_dist_x(m, x, &c) >= 2u) { return; }
    R(O_X) = R(O_X + x);
    a = (uint8_t)(R(O_SPAWN + x) - 0x0Eu - 1u);       /* SBC, the CMP's carry clear */
    if (a == 1u) { return; }
    R(0x6Cu) = a;
    R(0x30u) = 0x11u;
    R(O_ANIM) = 0x13u;
    R(O_TIMER) = 0u;
    R(O_FRAME) = 0u;
    R(O_FLAGS + x) = 0u;
}

/* ---- $EC (L12_B210): a lift across, him on it ------------------------------------------- */

static void routine_ec(Mm3Machine *m, uint8_t x)
{
    uint8_t keep;
    int t;
    if (R(O_Y + x) != 0x68u) {
        ++R(O_X + x);
        R(O_DIR + x) = 1u;
    } else {
        --R(O_X + x);
        R(O_DIR + x) = 2u;
    }
    keep = R(O_Y + x);
    --R(O_Y + x);
    t = mm3_player_touch(m, x);
    R(O_Y + x) = keep;
    if (t) { return; }
    R(0x36u) = R(O_DIR + x);
    R(0x37u) = 0u;
    R(0x38u) = 1u;
}

/* ---- $EE (L12_B245): comes down to $A8, then its pose ------------------------------------ */

static void routine_ee(Mm3Machine *m, uint8_t x)
{
    if (R(O_Y + x) != 0xA8u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 4u);
        if (R(O_Y + x) != 0xA8u) { return; }
        if (R(O_ANIM + x) != 0x6Cu) {
            mm3_set_anim(m, x, 0x6Cu);
            R(O_T0 + x) = 0x10u;
        }
    }
    if (R(O_ANIM + x) != 0x6Eu || R(O_T0 + x) == 0u) { return; }   /* @B265 */
    --R(O_T0 + x);
    R(O_TIMER + x) = 0u;
}

/* ---- $EF (L12_B27A): falls, drifting right; landed, its pose ---------------------------- */

static void routine_ef(Mm3Machine *m, uint8_t x)
{
    if (!mm3_move_vertical(m, x, 8u)) { ++R(O_X + x); return; }
    if (R(O_ANIM + x) != 0x6Cu) { mm3_set_anim(m, x, 0x6Cu); }
}

/* ---- $F0 (L12_B664): a boss that sends out $F1s; its bar the $F1s' count ----------------- */

static void f0_pick(Mm3Machine *m, uint8_t x, int c) /* L12_B732 */
{
    uint8_t y;
    R(0xE5u) = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    y = (uint8_t)(R(0xE5u) & 3u);
    R(O_T0 + x) = RD(0xB748u + y);
    R(O_DIR + x) = RD(0xB74Cu + y);
}

static void spawn_f1(Mm3Machine *m, uint8_t x)      /* L12_B756 */
{
    uint8_t y, k;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x18u);
    R(O_HIT + y) = 0xC2u;
    R(O_ID + y) = 0xF1u;
    R(O_HP + y) = 3u;
    R(O_SPAWN + y) = 0x80u;
    k = R(O_T2 + x);
    R(O_T2 + y) = k;
    R(z02) = k;
    R(O_DIR + y) = RD(0xB7C6u + k);
    R(O_VXSUB + y) = RD(0xB7CCu + k);
    R(O_VYSUB + y) = R(O_VXSUB + y);
    R(O_VX + y) = RD(0xB7D2u + k);
    R(O_VY + y) = R(O_VX + y);
    mm3_spawn_child(m, x, y, 0x5Eu);
    if (!(R(O_DIR + y) & 1u)) { R(O_SPRITE + y) &= 0xBFu; }
}

static void routine_f0(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(0x30u) != 9u) {                         /* Mega Man waits, the bar fills */
            R(0x30u) = 9u;
            R(0xB0u) = 0x80u;
            R(0x5Au) = 0x80u;
            R(0xB3u) = 0x8Eu;
            mm3_music_queue(m, 0x0Du, x);
        }
        if (R(0xB0u) != 0x9Cu) { return; }            /* @B682 */
        f0_pick(m, x, 1);                             /* the CMP's carry */
        ++R(O_FLAGS + x);
    }
    if (R(O_FLAGS + x) & 2u) { return; }              /* @B68E */
    if (R(O_ANIM + x) != 0x4Fu) {
        if (R(O_T1 + x) != 0u) { goto count; }
        if (R(O_T2 + x) >= 5u) { ++R(O_FLAGS + x); return; }
        if (R(O_T0 + x) != 0u) { goto walk; }
        mm3_set_anim(m, x, 0x4Fu);
    }
    if (R(O_FRAME + x) != 2u) { return; }             /* @B6B2 */
    spawn_f1(m, x);
    ++R(O_T2 + x);
    mm3_set_anim(m, x, 0x31u);
    ++R(O_T1 + x);
walk:                                                 /* @B6C7 */
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x20u); } else { c = mm3_move_left(m, x, 0x21u); }
    if (c) { R(O_DIR + x) ^= 3u; }
    --R(O_T0 + x);
    return;
count:                                                /* @B6ED: its $F1s still out? */
    R(z00) = 0u;
    R(z01) = 0x80u;
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        if ((R(O_FLAGS + y) & 0x80u) && R(z01) == R(O_SPAWN + y)) { ++R(z00); }
    }
    c = 1;                                            /* the CPY's */
    if (R(z00) == 0u) {
        uint8_t d;
        R(O_T1 + x) = 0u;
        d = RD(0xB750u + R(O_T2 + x));
        c = R(0xB0u) >= d;
        R(0xB0u) = (uint8_t)(R(0xB0u) - d);
        if ((R(0xB0u) & 0x1Fu) == 0u) { boss_explode(m, x); return; }
    }
    mm3_set_anim(m, x, 0x31u);                        /* @B71D */
    f0_pick(m, x, c);
}

/* ---- $F1 (L12_B7D8): a crawler on the walls; drops to the floor and back up ------------- */

static void f1_speed(Mm3Machine *m, uint8_t x)      /* both speeds from $B7CC/$B7D2 */
{
    uint8_t k = R(O_T2 + x);
    R(O_VYSUB + x) = RD(0xB7CCu + k);
    R(O_VXSUB + x) = R(O_VYSUB + x);
    R(O_VY + x) = RD(0xB7D2u + k);
    R(O_VX + x) = R(O_VY + x);
}

static void spawn_00(Mm3Machine *m, uint8_t x)      /* L12_B9B5: a puff, no routine */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x0Cu);
    R(O_ID + y) = 0u;
    R(O_HIT + y) = 0u;
    R(O_HP + y) = 0u;
    mm3_spawn_child(m, x, y, 0x67u);
}

static void spawn_f2(Mm3Machine *m, uint8_t x)      /* L12_B9EC */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_ID + y) = 0xF2u;
    R(O_HIT + y) = 0xCAu;
    R(O_HP + y) = 1u;
    mm3_spawn_child(m, x, y, 0x66u);
    if (!(R(O_DIR + y) & 1u)) { R(O_SPRITE + y) &= 0xBFu; }
}

static void f1_face(Mm3Machine *m, uint8_t x)       /* the sprite flipped by bit 0 of its way */
{
    if (R(O_DIR + x) & 1u) { R(O_SPRITE + x) &= 0xBFu; } else { R(O_SPRITE + x) |= 0x40u; }
}

static void f1_pose(Mm3Machine *m, uint8_t x)       /* L12_B989 */
{
    if (R(O_DIR + x) & 0x0Cu) { R(O_ANIM + x) = 0x62u; return; }
    f1_face(m, x);
    R(O_ANIM + x) = 0x64u;
}

static void f1_height(Mm3Machine *m, uint8_t x)     /* L12_B94A: past $45, a puff */
{
    if (R(O_T1 + x) == 0u) {
        if (R(O_Y + x) < 0x45u) { return; }
        spawn_00(m, x);
        f1_speed(m, x);
        ++R(O_T1 + x);
        return;
    }
    if (R(O_Y + x) >= 0x45u) { return; }
    spawn_00(m, x);
    R(O_T1 + x) = 0u;
    R(O_T3 + x) = 0u;
    ++R(O_FLAGS + x);
}

static void routine_f1(Mm3Machine *m, uint8_t x)
{
    uint8_t a;
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T1 + x) = 0u;
        R(O_T0 + x) = 0x78u;
        ++R(O_FLAGS + x);
    }
    if (R(O_FLAGS + x) & 2u) { goto jump; }
    f1_height(m, x);
    a = R(O_T0 + x);
    if (a == 0u) {
        if (R(O_Y + x) < 0x68u) {
            R(O_T0 + x) = 0x78u;
            --R(O_T0 + x);
            goto crawl;
        }
        spawn_f2(m, x);
        f1_pose(m, x);
        R(O_T0 + x) = 0xFFu;
        a = 0xFFu;
    }
    if (a != 0xFFu) { --R(O_T0 + x); }                /* @B815: $FF, it holds */
crawl:                                                /* @B81C */
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x0Cu); } else { c = mm3_move_left(m, x, 0x0Du); }
    if (c) {
        R(O_DIR + x) ^= 3u;
        if (R(O_DIR + x) & 0x0Cu) { return; }
        R(O_DIR + x) |= 8u;
        return;
    }
    if ((R(O_DIR + x) & 0x0Cu) == 0u) { return; }     /* @B847 */
    if (R(O_DIR + x) & 4u) {
        R(O_ANIM + x) = (R(O_T0 + x) == 0xFFu) ? 0x62u : 0x5Eu;
        c = mm3_move_down(m, x, 0x0Eu);
    } else {
        f1_face(m, x);
        R(O_ANIM + x) = (R(O_T0 + x) == 0xFFu) ? 0x64u : 0x60u;
        c = mm3_move_up(m, x, 0x0Fu);
    }
    if (c) { R(O_DIR + x) ^= 0x0Cu; }                 /* @B898 */
    return;
jump:                                                 /* @B8A3 */
    if (R(O_T3 + x) == 0u) {
        uint8_t k = R(O_T2 + x);
        R(O_VYSUB + x) = RD(0xB932u + k);
        R(O_VY + x) = RD(0xB938u + k);
        R(O_VXSUB + x) = RD(0xB93Eu + k);
        R(O_VX + x) = RD(0xB944u + k);
        ++R(O_T3 + x);
    }
    (void)mm3_move_vertical(m, x, 0x0Fu);
    if (!(R(0x10u) & 0x10u)) {
        if (R(O_DIR + x) & 1u) {
            c = mm3_move_right(m, x, 0x0Cu);
            R(O_SPRITE + x) &= 0xBFu;
        } else {
            c = mm3_move_left(m, x, 0x0Du);
            R(O_SPRITE + x) |= 0x40u;
        }
        if (!c) {                                     /* @B925 */
            if (!(R(O_VY + x) & 0x80u) || R(O_Y + x) < 0x20u) { return; }
        }
    }
    --R(O_FLAGS + x);                                 /* @B8FB: on a wall again */
    R(O_T1 + x) = 0u;
    R(O_T3 + x) = 0u;
    R(O_DIR + x) ^= 0x0Cu;
    f1_speed(m, x);
}

/* ---- $F2 (L12_BA2F): $F1's shot -- up, then zigzags; shot, or old, a puff ($19) --------- */

static void routine_f2(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VY + x) = 0u;
        R(O_T2 + x) = 0u;
        R(O_VYSUB + x) = 0x80u;
        R(O_T0 + x) = 0x32u;
        R(O_T1 + x) = 0xF0u;
        ++R(O_FLAGS + x);
    }
    if (!mm3_shot_hit(m, x)) {
        (void)mm3_sfx_queue(m, 0x18u, x);
        R(O_FLAGS + R(0x10u)) = 0u;
        goto puff;
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        mm3_sub_vy(m, x);
        if (--R(O_T0 + x) != 0u) { return; }
        R(O_T0 + x) = 2u;
        ++R(O_FLAGS + x);
        return;
    }
    if (!(R(O_DIR + x) & 1u)) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (--R(O_T0 + x) == 0u) {
        R(O_DIR + x) ^= 3u;
        R(O_T0 + x) = 4u;
    }
    if (--R(O_T1 + x) == 0u) {
        R(O_SPRITE + x) = 0x90u;
        goto puff;
    }
    if (R(O_T2 + x) == 0u) {                          /* @BAB6 */
        if (R(O_T1 + x) >= 2u) { return; }
        R(O_T1 + x) = 0xF2u;
        ++R(O_T2 + x);
        return;
    }
    if (R(O_T1 + x) >= 0x78u) { return; }             /* its last $78: it blinks */
    R(O_SPRITE + x) ^= 0x04u;
    return;
puff:                                                 /* @BAA6 */
    mm3_set_anim(m, x, 0x59u);
    R(O_T0 + x) = 0u;
    R(O_ID + x) = 0x19u;
}

/* ---- $F3 (L12_BADB): an unseen gun -- appears at random, fires $F4, hides ---------------- */

static void f3_place(Mm3Machine *m, uint8_t x, int c)   /* L12_BB25 */
{
    uint8_t a;
    R(O_T0 + x) = 0x78u;
    R(0xE5u) = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    a = (uint8_t)(R(0xE5u) & 3u);
    if (a < 2u) {                                     /* a side */
        R(O_X + x) = RD(0xBB6Du + a);
        R(O_DIR + x) = RD(0xBB6Fu + a);
        R(0xE4u) = (uint8_t)(R(0xE4u) + R(0xE5u));    /* the CMP's carry clear */
        R(O_Y + x) = RD(0xBB71u + (R(0xE4u) & 0x0Fu));
        return;
    }
    R(O_Y + x) = 0xCCu;                               /* the floor */
    R(0xE5u) = (uint8_t)(R(0xE4u) + R(0xE5u) + 1u);   /* the CMP's carry set */
    R(O_X + x) = RD(0xBB81u + (R(0xE5u) & 0x0Fu));
    R(O_DIR + x) = 8u;
}

static int spawn_f4(Mm3Machine *m, uint8_t x)       /* L12_BB91: the carry it leaves */
{
    uint8_t y;
    int c;
    if (mm3_free_slot_y(m, &y)) { return 1; }
    R(z00) = y;
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_HP + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_HIT + y) = 0x20u;
    if (!(R(O_DIR + x) & 8u)) {
        unsigned s;
        mm3_spawn_child(m, x, y, 0x5Du);
        R(O_DIR + y) = R(O_DIR + x);
        s = (unsigned)R(O_X + x) + RD(0xBC08u + (R(O_DIR + x) & 1u));
        c = (int)(s >> 8);
        R(O_X + y) = (uint8_t)s;
        R(O_Y + y) = R(O_Y + x);
    } else {
        R(O_DIR + y) = R(O_DIR + x);
        mm3_spawn_child(m, x, y, 0x5Cu);
        R(O_X + y) = R(O_X + x);
        c = R(O_Y + x) >= 0x18u;
        R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x18u);
    }
    R(O_ID + y) = 0xF4u;                              /* @BBF2 */
    R(O_SPRITE + y) |= 0x02u;
    R(O_VX + y) = 2u;
    R(O_VY + y) = 2u;
    return c;
}

static void routine_f3(Mm3Machine *m, uint8_t x, int c)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        f3_place(m, x, c);
        R(O_T3 + x) = 0x3Cu;
        ++R(O_FLAGS + x);
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (--R(O_T3 + x) != 0u) { return; }
        ++R(O_FLAGS + x);
    }
    if (--R(O_T0 + x) == 0u) {                        /* @BAFC */
        c = spawn_f4(m, x);
        f3_place(m, x, c);
        R(O_SPRITE + x) = 0x94u;
        --R(O_T1 + x);
        return;
    }
    if (R(O_T1 + x) != 0u || R(O_T0 + x) >= 0x3Cu) { return; }
    R(O_SPRITE + x) = 0x90u;
    ++R(O_T1 + x);
}

/* ---- $F4 (L12_BC0A): $F3's shot -- a platform that carries him; a wall ends it ---------- */

static void routine_f4(Mm3Machine *m, uint8_t x)
{
    int c;
    if (R(O_DIR + x) & 8u) {
        (void)mm3_move_up(m, x, 9u);
        if (R(O_Y + x) >= 0x48u) { goto ride; }
        goto gone;
    }
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 8u); } else { c = mm3_move_left(m, x, 9u); }
    if (!c) { goto ride; }
gone:                                                 /* @BC36 */
    R(O_FLAGS + x) = 0u;
    R(O_SPAWN + x) = 0xFFu;
    return;
ride:                                                 /* @BC48 */
    if (mm3_dist_x(m, x, &c) >= 0x18u) { return; }
    if (mm3_dist_y(m, x, &c) >= 0x14u) { return; }
    if (R(O_DIR + x) & 8u) { return; }
    R(0x36u) = (R(O_DIR + x) & 2u) ? 2u : 1u;
    R(0x37u) = 0u;
    R(0x38u) = 2u;
}

/* ---- $F5 (L12_BC7D): the holograms -- three, one true; it shoots $8F ------------------- */

static void spawn_f5(Mm3Machine *m, uint8_t x)      /* L12_BDE2: from $01 in the tables, till $02 is 2 */
{
    uint8_t y;
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_DIR + y) = RD(0xBE5Cu + R(z01));
        R(O_X + y) = 0x80u;
        R(O_Y + y) = RD(0xBE4Cu + R(z01));
        R(O_VX + y) = 1u;
        mm3_spawn_child(m, x, y, 0x13u);
        R(O_T2 + y) = 0u;
        R(O_T3 + y) = 0u;
        R(O_VXSUB + y) = 0u;
        R(O_ID + y) = 0xF5u;
        R(O_HP + y) = 0xF5u;
        R(O_SPAWN + y) = 0xF5u;
        R(O_FLAGS + y) = 0x81u;
        R(O_T0 + y) = 0x3Cu;
        R(O_T1 + y) = 0x36u;
        R(O_SPRITE + y) = 0x94u;
        R(O_HIT + y) = 0x81u;
        ++R(z01);
    } while (++R(z02) < 2u);
}

static void f5_again(Mm3Machine *m, uint8_t x)      /* L12_BE6C: the true one picks the next places */
{
    uint8_t k;
    if (R(O_SPAWN + x) != 0x2Cu) { R(O_FLAGS + x) = 0u; return; }
    R(0xE4u) = (uint8_t)(R(0xE4u) + R(0xE5u) + 1u);   /* the CMP's carry */
    k = (uint8_t)(R(0xE4u) & 7u);
    R(O_Y + x) = RD(0xBEA0u + k);
    R(O_DIR + x) = RD(0xBEA8u + k);
    R(O_HIT + x) = 0xC1u;
    R(z01) = RD(0xBEB0u + k);
    R(z02) = 0u;
    spawn_f5(m, x);
}

static int spawn_8f(Mm3Machine *m, uint8_t x)       /* L12_BEB8: aimed; the carry it leaves */
{
    uint8_t y;
    int c;
    if (mm3_free_slot_y(m, &y)) { return 1; }
    R(z00) = y;
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = (uint8_t)(R(O_X + x) + RD(0xBF15u + (R(O_DIR + x) & 1u)));
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_HP + y) = 0u;
    R(O_VXSUB + y) = 0x19u;
    R(z02) = 0x19u;
    R(O_VX + y) = 4u;
    R(0x03u) = 4u;
    R(0x0Fu) = y;
    R(0x0Eu) = x;
    c = aim_c(m, y);
    y = R(0x0Fu);
    x = R(0x0Eu);
    R(O_DIR + y) = R(0x0Cu);
    mm3_spawn_child(m, x, y, 0x73u);
    R(O_ID + y) = 0x8Fu;
    R(O_HIT + y) = 0x8Bu;
    return c;
}

static void routine_f5(Mm3Machine *m, uint8_t x)
{
    uint8_t s;
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(0x30u) != 9u) {
            R(0x30u) = 9u;
            R(0xB0u) = 0x80u;
            R(0xB3u) = 0x8Eu;
            mm3_music_queue(m, 0x0Du, x);
        }
        if (R(0xB0u) != 0x9Cu) { return; }            /* @BC99 */
        R(O_FLAGS + x) |= 0x40u;
        R(z01) = 0u;
        R(z02) = 0u;
        spawn_f5(m, x);
        R(O_T0 + x) = 0x3Cu;
        R(O_T1 + x) = 0x36u;
        R(O_DIR + x) = 1u;
        ++R(O_FLAGS + x);
    }
    s = (uint8_t)(R(O_FLAGS + x) & 0x0Fu);            /* @BCC2 */
    if (s == 2u) { goto glide; }
    if (s == 3u) { goto vanish; }
    if (R(O_SPRITE + x) & 0x04u) {                    /* unseen a while, then it appears */
        if (--R(O_T0 + x) != 0u) { return; }
        R(O_SPRITE + x) ^= 0x04u;
    }
    if (R(O_FRAME + x) != 4u) { return; }             /* @BCE6 */
    mm3_set_anim(m, x, 4u);
    R(O_T0 + x) = 0x3Cu;
    ++R(O_FLAGS + x);
    return;
glide:                                                /* @BCFB */
    if (R(O_DIR + x) & 1u) {
        R(O_SPRITE + x) |= 0x40u;
        mm3_add_vx(m, x);
    } else {
        R(O_SPRITE + x) &= 0xBFu;
        mm3_sub_vx(m, x);
    }
    if (--R(O_T1 + x) == 0u) {
        R(O_DIR + x) ^= 3u;
        R(O_T1 + x) = 0x6Cu;
        ++R(O_T2 + x);
    }
    if (R(O_T2 + x) >= 2u && R(O_T1 + x) < 0x36u) {   /* @BD30: back in the middle */
        ++R(O_FLAGS + x);
        R(O_T3 + x) = 0x1Eu;
        R(O_HIT + x) = 0xA1u;
        mm3_set_anim(m, x, 1u);
        return;
    }
    if (--R(O_T0 + x) == 0u) {                        /* @BD50 */
        mm3_set_anim(m, x, 5u);
        c = spawn_8f(m, x);
        R(0xE4u) = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
        R(O_T0 + x) = RD(0xBDDEu + (R(0xE4u) & 3u));
    }
    if (R(O_ANIM + x) == 4u || R(O_FRAME + x) == 0u || R(O_FRAME + x) != 3u) { return; }   /* @BD6C */
    mm3_set_anim(m, x, 4u);
    return;
vanish:                                               /* @BD82 */
    if (R(O_ANIM + x) != 0x13u) {
        if (--R(O_T3 + x) != 0u) { return; }
        mm3_set_anim(m, x, 0x13u);
        R(O_T3 + x) = 0x3Cu;
        return;
    }
    if (!(R(O_SPRITE + x) & 0x04u)) {                 /* @BD99 */
        if (R(O_FRAME + x) != 4u) { return; }
        f5_again(m, x);
        R(O_SPRITE + x) ^= 0x04u;
    }
    if (--R(O_T3 + x) != 0u) { return; }              /* @BDB2 */
    R(O_T0 + x) = 6u;
    R(O_T1 + x) = 0x36u;
    R(O_T2 + x) = 0u;
    R(O_T3 + x) = 0u;
    mm3_set_anim(m, x, 0x13u);
    R(O_SPRITE + x) = 0x94u;
    R(O_X + x) = 0x80u;
    R(O_FLAGS + x) = 0xC1u;
}

/* ---- $F9 (L12_B290): falls to $B0; bursts into four $FA, or at last makes $FB ---------- */

static void spawn_fa(Mm3Machine *m, uint8_t x)      /* @B2AB: four pieces */
{
    uint8_t y, k;
    R(z00) = 3u;
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        mm3_spawn_child(m, x, y, 0x78u);
        R(O_ID + y) = 0xFAu;
        R(O_HIT + y) = 0u;
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_VXSUB + y) = R(O_XSCR + x);               /* (the screen, as its X fraction) */
        R(O_VYSUB + y) = 0x44u;
        R(O_VY + y) = 3u;
        R(z01) = x;
        R(z02) = R(O_X + x);
        k = R(z00);
        R(O_Y + y) = RD(0xB37Au + k);
        R(O_X + y) = (uint8_t)(R(z02) + RD(0xB37Eu + k));
        R(O_DIR + y) = RD(0xB382u + k);
        R(O_VX + y) = RD(0xB386u + k);
        x = R(z01);
    } while ((int8_t)--R(z00) >= 0);
}

static void routine_f9(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    int i;
    mm3_object_move_y(m, x);
    if (0xB0u >= R(O_Y + x)) { return; }
    R(O_Y + x) = 0xB0u;
    if (R(O_T0 + x) == 2u) { R(0x0310u) = 0u; return; }
    if (R(O_T0 + x) < 2u) {
        R(O_FLAGS + x) = 0u;
        spawn_fa(m, x);
        return;
    }
    R(0x0580u) |= 0x04u;                              /* @B307: Mega Man unseen */
    if (R(O_T1 + x) == 0x3Cu) {
        mm3_set_anim(m, x, 0x79u);
        R(0x0560u) = x;
        R(O_ID + x) = 0u;
        R(O_Y + x) = 0xB4u;
        spawn_fa(m, x);
        return;
    }
    if (++R(O_T1 + x) != 0u) { return; }
    if (mm3_free_slot_y(m, &y)) { return; }
    mm3_spawn_child(m, x, y, 0x7Du);
    R(O_Y + y) = 0u;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_T0 + y) = R(O_XSCR + x);
    R(O_HIT + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 0u;
    R(O_ID + y) = 0xFBu;
    R(O_DIR + y) = 1u;
    for (i = 7; i >= 0; --i) {
        R(0x0610u + (unsigned)i) = RD(0xB46Cu + (unsigned)i);
        R(0x0630u + (unsigned)i) = R(0x0610u + (unsigned)i);
    }
    R(zpalette_update_flag) = 0xFFu;
}

/* ---- $FA (L12_B38A): a piece, falling its way; gone below $B8 ------------------------- */

static void routine_fa(Mm3Machine *m, uint8_t x)
{
    mm3_object_move_y(m, x);
    if (R(O_Y + x) >= 0xB8u) { R(O_FLAGS + x) = 0u; return; }
    by_dir1(m, x);
}

/* ---- $FB (L12_B3A7): drops in, lands at $94, the text; jumps away, Mega Man back -------- */

static void routine_fb(Mm3Machine *m, uint8_t x)
{
    mm3_object_move_y(m, x);
    if (R(O_DIR + x) & 2u) {                          /* leaving */
        if (0xB4u >= R(O_Y + x)) { goto move; }
        R(O_FLAGS + x) = 0u;
        R(0x0300u) = 0x81u;
        R(O_FLAGS + R(0x0560u)) = 0u;
        R(0x0500u) = 0u;
        R(0x30u) = 0x0Du;
        R(0x0580u) &= 0xFBu;
        return;
    }
    if (0x94u >= R(O_Y + x)) { goto still; }          /* @B3DA */
    R(O_Y + x) = 0x94u;
    if (R(O_ANIM + x) == 0x7Au) { goto talk; }
    if (R(O_ANIM + x) == 0x7Bu) {
        mm3_set_anim(m, x, 0x7Au);
        R(0xB8u) = 0u;
    }
    if (R(O_FRAME + x) != 4u) { return; }             /* @B3F8 */
    mm3_set_anim(m, x, 0x7Bu);
    R(O_VYSUB + x) = 0xA3u;
    R(O_VY + x) = 4u;
    R(O_VXSUB + x) = 0x9Bu;
    R(O_VX + x) = 2u;
still:                                                /* @B418 */
    R(O_TIMER + x) = 0u;
move:                                                 /* @B41D */
    by_dir1(m, x);
    return;
talk:                                                 /* @B42A: a letter a frame, from $3C */
    if (++R(O_T0 + x) != 0x3Cu) { return; }
    if (R(0xB8u) == 0u) {
        --R(O_T0 + x);
        R(zirq_index_undo) = 0x11u;
        R(zscanline_undo) = 0xD0u;
        R(0xB8u) = 0x0Au;
        text_call(m, x, 1);
        return;
    }
    text_call(m, x, 0);
    if (R(0xB8u) != 0xFFu) { --R(O_T0 + x); return; }
    R(O_VYSUB + x) = 0xA3u;
    R(O_VY + x) = 4u;
    mm3_set_anim(m, x, 0x7Bu);
    R(O_DIR + x) = 2u;
}

/* ---- $1F (L1C_9B44): lands, faces him; drops $24 on him from the top ------------------- */

static uint8_t spawn_24(Mm3Machine *m, uint8_t x)   /* L1C_9BE2: Y as it leaves it ($0F: none) */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return y; }
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = 4u;
    R(O_T0 + y) = R(O_Y + x);
    mm3_spawn_child(m, x, y, 0x94u);
    R(O_HIT + y) = 0xCAu;
    R(O_ID + y) = 0x24u;
    R(O_HP + y) = 8u;
    return y;
}

static void routine_1f(Mm3Machine *m, uint8_t x)
{
    uint8_t d, y;
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (mm3_dist_x(m, x, &c) >= 0x76u) { return; }
        ++R(O_FLAGS + x);
        (void)mm3_face_sprite(m, x);
    }
    if (R(O_SPRITE + x) & 0x04u) { R(O_SPRITE + x) ^= 0x04u; }   /* @9B58 */
    if (!(R(O_FLAGS + x) & 2u)) {
        if (!mm3_move_vertical(m, x, 0x24u)) { return; }
        ++R(O_FLAGS + x);
    }
    d = R(O_DIR + x);                                 /* @9B78 */
    mm3_face(m, x);
    if (d != R(O_DIR + x)) { R(O_SPRITE + x) ^= 0x40u; }
    if (R(O_T1 + x) == 0u) {
        R(z00) = spawn_24(m, x);
        R(O_T0 + x) = R(z00);
        R(O_T1 + x) = 0x78u;
        R(O_T2 + x) = 0u;
    }
    if (R(O_T2 + x) == 0u) {                          /* @9BA6: its $24 near its height? */
        y = R(O_T0 + x);
        d = (uint8_t)(R(O_Y + y) - R(O_Y + x));
        if (R(O_Y + y) < R(O_Y + x)) { d = (uint8_t)(0u - d); }
        if (d >= 0x30u) { return; }
        if (R(O_ANIM + x) != 0x39u) {
            mm3_set_anim(m, x, 0x39u);
            ++R(O_T2 + x);
            return;
        }
    }
    --R(O_T1 + x);                                    /* @9BD1 */
    if ((R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
    mm3_set_anim(m, x, 0x38u);
}

/* ---- $24 (L1C_9C19): falls; at its parent's height, aimed at him as $0B ---------------- */

static void routine_24(Mm3Machine *m, uint8_t x)
{
    uint8_t d;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 4u;
        ++R(O_FLAGS + x);
    }
    mm3_add_vy(m, x);
    d = (uint8_t)(R(O_Y + x) - R(O_T0 + x));
    if (R(O_Y + x) < R(O_T0 + x)) { d = (uint8_t)(0u - d); }
    if (d >= 0x20u) { return; }
    R(z02) = 0x80u;
    R(0x03u) = 4u;
    mm3_aim(m, x);
    R(O_DIR + x) = R(0x0Cu);
    R(O_ID + x) = 0x0Bu;
}

/* ---- $0B (L1C_9F49): flies its way; a wall bursts it into four $0C (@9F6C) -------------- */

static void routine_0b(Mm3Machine *m, uint8_t x)
{
    uint8_t y, o, i;
    unsigned s;
    int c;
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x0Cu); } else { c = mm3_move_left(m, x, 0x0Du); }
    if (!c) {
        if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
        return;
    }
    R(O_FLAGS + x) = 0u;
    R(z01) = 0u;
    R(O_SPAWN + x) = 0xFFu;
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        o = (uint8_t)(R(O_DIR + x) & 2u);
        s = (unsigned)R(O_X + x) + RD(0xA731u + o);
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0xA732u + o) + (s >> 8));
        R(O_X + y) = (uint8_t)s;
        R(O_Y + y) = R(O_Y + x);
        mm3_spawn_child(m, x, y, 0x5Bu);
        R(O_ID + y) = 0x0Cu;
        R(O_HIT + y) = 0x8Bu;
        R(O_HP + y) = 0u;
        R(z02) = x;
        i = R(z01);
        R(O_DIR + y) = RD(0x9FE3u + i);
        R(O_VYSUB + y) = RD(0x9FE7u + i);
        R(O_VY + y) = RD(0x9FEBu + i);
        R(O_VXSUB + y) = RD(0x9FEFu + i);
        R(O_VX + y) = RD(0x9FF3u + i);
        x = R(z02);
    } while (++R(z01) < 4u);
}

/* ---- $50 (L1D_BB34, $8F's routine): drifts its way, both axes ------------------------- */

static void routine_50(Mm3Machine *m, uint8_t x)
{
    by_dir1(m, x);
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
}

/* ---- $74 (L1D_B9AC): a shell only certain shots (anim $AC/$AF, slots 1-2) break -------- */

static void routine_74(Mm3Machine *m, uint8_t x)
{
    uint8_t y = 1u;
    unsigned n = 0u;
    do {
        if ((R(O_FLAGS + y) & 0x80u) && (R(O_ANIM + y) == 0xACu || R(O_ANIM + y) == 0xAFu)) {
            if (!shot_hit_y(m, x, &y)) {
                (void)mm3_sfx_queue(m, 0x18u, x);
                R(O_FLAGS + R(0x10u)) = 0u;
                mm3_set_anim(m, x, 0x71u);
                R(O_T0 + x) = 0u;
                R(O_ID + x) = 0x19u;
                return;
            }
            if (++n > 0x100u) { (void)MM3_FAULT(m); return; } /* Y back at 1: the ROM would loop for good */
        }
    } while (++y < 3u);
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_wily2(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    switch (id) {
    case 0x0B: routine_0b(m, x); return 1;
    case 0x1F: routine_1f(m, x); return 1;
    case 0x24: routine_24(m, x); return 1;
    case 0x50: routine_50(m, x); return 1;
    case 0x74: routine_74(m, x); return 1;
    case 0xE8: routine_e8(m, x); return 1;
    case 0xE9: routine_e9(m, x); return 1;
    case 0xEA: routine_ea(m, x); return 1;
    case 0xEB: routine_eb(m, x); return 1;
    case 0xEC: routine_ec(m, x); return 1;
    case 0xEE: routine_ee(m, x); return 1;
    case 0xEF: routine_ef(m, x); return 1;
    case 0xED: return 1;                              /* L12_A027: NOP NOP RTS -- a marker */
    case 0xF0: routine_f0(m, x); return 1;
    case 0xF1: routine_f1(m, x); return 1;
    case 0xF2: routine_f2(m, x); return 1;
    case 0xF3: routine_f3(m, x, c); return 1;
    case 0xF4: routine_f4(m, x); return 1;
    case 0xF5: routine_f5(m, x); return 1;
    case 0xF6: case 0xF7: case 0xF8: return 1;         /* $A057: RTS */
    case 0xF9: routine_f9(m, x); return 1;
    case 0xFA: routine_fa(m, x); return 1;
    case 0xFB: routine_fb(m, x); return 1;
    default: return 0;
    }
}
