/* mm5_boss.c -- a Robot Master's arrival (type $B3, bank $0A $A2B3), Crystal
 * Man (type $83, bank $07 $A290) and his crystals ($84, $85), his defeat
 * (type $B4, $0AA129) and the victory's start (docs/MM456_PORT_PLAN.md, Q4),
 * transcribed.  Dispatched by handler from mm5_enemies.c. */
#include "core/mm5_enemies.h"

#include "core/mm5_game.h"

#include "core/mm5_objects.h"
#include "core/mm5_physics.h"
#include "core/mm5_player.h"
#include "core/mm5_stage.h"
void mm5_divide16(Mm5Machine *m, uint8_t x);        /* $FF22D (mm5_enemy_lib.h) */

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))

static void handler(Mm5Machine *m, uint8_t x, uint16_t h)
{
    R(0x0588u + x) = (uint8_t)h;
    O(MM5_O_HANDLER, x) = (uint8_t)(h >> 8);
}

/* $FF16F: a free slot of 8-23 in Y ($18 when none: the carry set). */
static uint8_t free_y(Mm5Machine *m)
{
    uint8_t y;
    for (y = 8u; y != 0x18u; ++y) {
        if (O(MM5_O_TYPE, y) == 0u) { break; }
    }
    m->carry = y == 0x18u;
    return y;
}

/* ---- the arrival (type $B3, bank $0A) ----------------------------------------- */

/* $0AA33A: posed ($A3C0 by the stage: the frame), the bar on ($2F, $56), it
 * fills a unit every 4 frames; full ($1C), the boss is made ($A3CC anim,
 * $A3D8 type, $A3E4 flags) and Mega Man is free. */
static void arrive_pose(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    y = O(MM5_O_VARA, x);
    if (O(MM5_O_FRAME, x) != RD(0xA3C0u + y)) { return; }
    R(0x56) = x;
    R(0x2F) = 0x80u;
    handler(m, x, 0xA375u);
    if (O(MM5_O_ANIM, x) == 0x20u) {
        y = free_y(m);
        if (!m->carry) {
            mm5_spawn_at(m, x, y, 0x21u);
            O(MM5_O_TYPE, y) = 0x6Du;
            R(0x0408u + y) = 0u;
            O(MM5_O_YLO, y) = 0x8Cu;
        }
    }
    /* $A375 */
    O(MM5_O_TIMER, x) = 0u;
    if (R(0x9D) & 3u) { return; }
    mm5_sfx(m, 0x26u, x);
    ++O(MM5_O_LIFE, x);
    if (O(MM5_O_LIFE, x) != 0x1Cu) { return; }
    y = O(MM5_O_VARA, x);
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, RD(0xA3CCu + y));
    O(MM5_O_TYPE, x) = RD(0xA3D8u + y);
    R(0x0408u + x) = RD(0xA3E4u + y);
    O(MM5_O_LIFE, x) = 0x1Cu;
    R(0x30) = 0u;
}

/* $0AA375: the bar filling. */
static void arrive_fill(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    O(MM5_O_TIMER, x) = 0u;
    if (R(0x9D) & 3u) { return; }
    mm5_sfx(m, 0x26u, x);
    ++O(MM5_O_LIFE, x);
    if (O(MM5_O_LIFE, x) != 0x1Cu) { return; }
    y = O(MM5_O_VARA, x);
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, RD(0xA3CCu + y));
    O(MM5_O_TYPE, x) = RD(0xA3D8u + y);
    R(0x0408u + x) = RD(0xA3E4u + y);
    O(MM5_O_LIFE, x) = 0x1Cu;
    R(0x30) = 0u;
}

/* $0AA31A: falling in to the floor ($A3B4 by the stage). */
static void arrive_fall(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    O(MM5_O_TIMER, x) = 0u;
    mm5_gravity_process(m, x);
    y = O(MM5_O_VARA, x);
    a = RD(0xA3B4u + y);
    if (a >= O(MM5_O_YLO, x)) { return; }
    O(MM5_O_YLO, x) = a;
    handler(m, x, 0xA33Au);
    arrive_pose(m, x);
}

/* $0AA2B3: Mega Man on the floor in the room: the music, he waits (state
 * $19), the boss falls in -- or, beaten before ($6E), he goes (state $10). */
static void arrive(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    if (R(0x30) != 0u) { return; }
    if (R(0xAF) == 0u && R(0x27) == 0u) {              /* Gravity Man's: turned over */
        R(0xAF) = 1u;
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x40u);
        return;
    }
    a = O(MM5_O_YLO, 0u);
    if (a < 0xA0u && a >= 0x40u) { return; }
    y = R(0x26);
    if (y < 8u && (RD(0xF2B2u + y) & R(0x6E))) {
        R(0x30) = 0x10u;
        return;
    }
    O(MM5_O_FRAME, x) = 0u;
    O(MM5_O_TIMER, x) = 0u;
    R(0x30) = 0x19u;
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    mm5_music(m, 0x0Au, x);
    handler(m, x, 0xA31Au);
    a = R(0x26);
    if (a == 0x0Eu) { a = (uint8_t)(O(MM5_O_XHI, x) & 7u); }
    O(MM5_O_VARA, x) = a;
    arrive_fall(m, x);
}

/* ---- his defeat (type $B4, bank $0A $A129) ------------------------------------ */

/* $1C84BF: the music stopped, every slot of 8-23 but X emptied. */
static void clear_but(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_music(m, 0xF0u, x);
    R(0x00) = x;
    for (y = 0x17u; y != 7u; --y) {
        if (y != R(0x00)) { mm5_slot_delete(m, y); }
    }
}

/* $0AA276: the victory's music, the buster's colours (the buster in hand),
 * slots 1-4 emptied, his walking speed. */
static void victory_start(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_sfx(m, 0xF1u, x);
    if (R(0x32) == 0u) {
        for (y = 3u; y != 0u; --y) {
            R(0x0610u + y) = R(0x0630u + y) = RD(0xA2ADu + y);
        }
        R(0x18) = 0xFFu;
    }
    for (y = 4u; y != 0u; --y) { mm5_slot_delete(m, y); }
    O(MM5_O_XSFRAC, 0u) = 0x4Cu;
    O(MM5_O_XSPEED, 0u) = 1u;
}

/* $0AA1C5: $FF frames; then, Mega Man on his feet, the victory (state
 * $18), the slot emptied, him facing the room's middle. */
static void defeat_wait(Mm5Machine *m, uint8_t x)
{
    if (m->ga.on) { mm5_ga_defeat_wait(m, x); }        /* the gauntlet's win flow (mm5_game.c) */
    if (O(MM5_O_VARA, x) != 0u && --O(MM5_O_VARA, x) != 0u) { return; }
    if (R(0x30) != 0u) { return; }
    R(0x34) = 0u;
    R(0x33) = 0u;
    mm5_anim_set(m, 0u, 1u);
    R(0x30) = 0x18u;
    victory_start(m, x);
    O(MM5_O_VARA, 0u) = 0xFFu;
    mm5_slot_delete(m, x);
    O(MM5_O_DIR, 0u) = 1u;
    if (O(MM5_O_XLO, 0u) >= 0x80u) { O(MM5_O_DIR, 0u) = 2u; }
}

/* $0AA129: the boss's sixteen pieces (type 3) from his place, the sound,
 * the others gone; then the wait. */
static void defeat(Mm5Machine *m, uint8_t x)
{
    uint8_t y, k;
    if (R(0xAF) != 0u) {
        R(0xAF) = 0u;
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xBFu);
    }
    clear_but(m, x);
    R(0x11) = 0x0Fu;
    for (;;) {
        for (y = 0x17u; y != 5u; --y) {
            if (O(MM5_O_TYPE, y) == 0u) { break; }
        }
        if (y == 5u) { break; }
        mm5_spawn_at(m, x, y, 0x19u);
        O(MM5_O_FLAGS, y) = 0x80u;
        O(MM5_O_TYPE, y) = 3u;
        R(0x0408u + y) = 0u;
        O(MM5_O_VARA, y) = 0u;
        O(MM5_O_VARB, y) = 0u;
        k = R(0x11);
        O(MM5_O_XSFRAC, y) = RD(0x83BCu + k);
        O(MM5_O_XSPEED, y) = RD(0x83CCu + k);
        if (O(MM5_O_XSPEED, y) & 0x80u) { O(MM5_O_VARA, y) = 0xFFu; }
        O(MM5_O_YSFRAC, y) = RD(0x83DCu + k);
        O(MM5_O_YSPEED, y) = RD(0x83ECu + k);
        if (O(MM5_O_YSPEED, y) & 0x80u) { O(MM5_O_VARB, y) = 0xFFu; }
        x = R(0xA6);
        if ((int8_t)--R(0x11) < 0) { break; }
    }
    mm5_sfx(m, 0x1Du, x);
    mm5_anim_set(m, x, 0u);
    handler(m, x, 0xA1C5u);
    O(MM5_O_VARA, x) = 0xFFu;
    if (R(0x26) == 0x0Eu) {                            /* $0AA1B5: a refight (Wily 3): the way back ($B0) */
        mm5_slot_delete(m, x);
        O(MM5_O_TYPE, x) = 0xB0u;
        mm5_anim_set(m, x, 0x74u);
        mm5_speed_y_reset(m, x);
    }
}

/* $0AA0CA: $80 frames ($A2A4); then the capsule's (type $C0) end: Mega
 * Man's wait $78, the view's split off ($99, $FD, $FA); a castle boss's:
 * on his feet, the victory (state $18); the slot emptied. */
static void wily_defeat_wait(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u && --O(MM5_O_VARA, x) != 0u) { return; }
    if (O(MM5_O_TYPE, x) == 0xC0u) {
        O(MM5_O_VARA, 0u) = 0x78u;
        R(0x99) = 0u;
        R(0xFD) = 0u;
        R(0xFA) = 0u;
    } else {
        if (R(0x30) != 0u) { return; }
        victory_start(m, x);
        R(0x30) = 0x18u;
    }
    mm5_slot_delete(m, x);
}

/* $0AA09C: the room's colour ($0610 from $A2B1) flashing every 8 frames
 * for $80; then the wait ($A0CA, $80 more). */
static void wily_defeat_flash(Mm5Machine *m, uint8_t x)
{
    if ((O(MM5_O_VARA, x) & 7u) == 0u) {
        R(0x0610) = RD(0xA2B1u + ((O(MM5_O_VARA, x) >> 3) & 1u));
        R(0x18) = 0xFFu;
    }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    handler(m, x, 0xA0CAu);
    O(MM5_O_VARA, x) = 0x80u;
    wily_defeat_wait(m, x);
}

/* $0AA053: a Wily castle boss beaten (the Wily boss death branch): the
 * music off and the others gone ($84BF), the palette and CHR animations
 * off, his look 0, colours $0604-$060F / $0624-$062F black; a slot for the
 * blast (type $30, $FEAA4); then the flashing ($A09C, $80 frames).  With
 * no slot free, again next frame. */
static void wily_defeat_body(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    int i;
    R(0x05F0) = 0u;
    R(0x05F1) = 0u;
    R(0x05F2) = 0u;
    R(0x05F3) = 0u;
    R(0x05D0) = 0u;
    mm5_anim_set(m, x, 0u);
    for (i = 0x0B; i >= 0; --i) { R(0x0604u + (unsigned)i) = R(0x0624u + (unsigned)i) = 0x0Fu; }
    R(0x18) = 0xFFu;
    y = free_y(m);
    if (m->carry) { return; }
    mm5_spawn_at(m, x, y, 0u);
    O(MM5_O_TYPE, y) = 0x30u;
    R(0x0408u + y) = 0u;
    handler(m, x, 0xA09Cu);
    O(MM5_O_VARA, x) = 0x80u;
    wily_defeat_flash(m, x);
}

static void wily_defeat(Mm5Machine *m, uint8_t x)
{
    clear_but(m, x);
    wily_defeat_body(m, x);
}

/* $0AA1F8: the Wily Capsule beaten: the others gone ($84BF); Wily (type
 * $BA, look $6C, bit 5 of $0528 off) in a slot ($FF16F: its carry not
 * looked at) thrown up at $05.A9, across at the speed that takes him to
 * $D4 in the frames of his height's row ($A3ED, $FF22D), his slot kept in
 * Mega Man's $04F8; the colours $0610-$061F / $0630-$063F from $A3F8, the
 * sound $F1, slots 1-4 emptied and Mega Man's walk ($A291); unless he is
 * dead ($30 >= 7): state $1C and the capsule's own end ($A056). */
static void capsule_defeat(Mm5Machine *m, uint8_t x)
{
    uint8_t y, i;
    int k;
    clear_but(m, x);
    y = free_y(m);
    mm5_spawn_at(m, x, y, 0x6Cu);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) & 0xDFu);
    O(MM5_O_TYPE, y) = 0xBAu;
    R(0x0408u + y) = 0u;
    O(MM5_O_YSFRAC, y) = 0xA9u;
    O(MM5_O_YSPEED, y) = 5u;
    R(0x00) = 0u;
    R(0x02) = 0u;
    R(0x01) = (uint8_t)(0xD4u - O(MM5_O_XLO, x));
    i = (uint8_t)(O(MM5_O_YLO, x) >> 4);
    m->carry = (O(MM5_O_YLO, x) >> 3) & 1u;           /* (the last LSR's) */
    R(0x03) = RD(0xA3EDu + i);
    R(0x0F) = y;
    mm5_divide16(m, i);
    y = R(0x0F);
    x = R(0xA6);
    O(MM5_O_XSFRAC, y) = R(0x04);
    O(MM5_O_XSPEED, y) = R(0x05);
    O(MM5_O_VARG, 0u) = R(0x0F);
    for (k = 0x0F; k >= 0; --k) { R(0x0610u + (unsigned)k) = R(0x0630u + (unsigned)k) = RD(0xA3F8u + (unsigned)k); }
    mm5_sfx(m, 0xF1u, x);
    for (i = 4u; i != 0u; --i) { mm5_slot_delete(m, i); }   /* $A291 */
    O(MM5_O_XSFRAC, 0u) = 0x4Cu;
    O(MM5_O_XSPEED, 0u) = 1u;
    if (R(0x30) >= 7u) { return; }
    R(0x30) = 0x1Cu;
    wily_defeat_body(m, x);
}

/* $0AA03D: $3C frames, then up ($E94A) and off the top: gone. */
static void press_rise(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u && --O(MM5_O_VARA, x) != 0u) { return; }
    mm5_move_up_alt(m, x);
    if (O(MM5_O_YHI, x) != 0u) { mm5_slot_delete(m, x); }
}

/* $0AA000: the Wily Press beaten: the others gone ($84BF); a slot (type
 * $AD) for the blast and the flashing ($A056: $A053's without the
 * clearing); the Press's look $59, up at 1.5 after $3C frames ($A03D).
 * With no slot free, again next frame. */
static void press_defeat(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    clear_but(m, x);
    y = free_y(m);
    if (m->carry) { return; }
    handler(m, x, 0xA03Du);
    R(0x0408u + y) = 0u;
    mm5_spawn_at(m, x, y, 0u);
    O(MM5_O_TYPE, y) = 0xADu;
    mm5_anim_set(m, x, 0x59u);
    handler(m, y, 0xA056u);
    O(MM5_O_YSFRAC, x) = 0x80u;
    O(MM5_O_YSPEED, x) = 1u;
    O(MM5_O_VARA, x) = 0x3Cu;
    press_rise(m, x);
}

/* ---- Crystal Man (type $83, bank $07) ------------------------------------------ */

static void crystal_jump(Mm5Machine *m, uint8_t x, uint8_t y);

/* $07A3C7: his crystals -- on the ground, three that bounce ($84: angles
 * 2, 6, $0A, $0E); in the air, one aimed at Mega Man ($85). */
static void crystal_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x0F) = x;
    if (O(MM5_O_VARB, x) == 0u) {
        R(0x0E) = 2u;
        for (;;) {
            y = free_y(m);
            if (m->carry) { return; }
            R(0x0408u + y) = 0x87u;
            O(MM5_O_TYPE, y) = 0x84u;
            O(MM5_O_VARA, y) = 0xF0u;
            mm5_spawn_at(m, x, y, 0x27u);
            mm5_speed_dir(m, y, R(0x0E), 0x10u);
            x = R(0x0F);
            if (R(0x0E) == 0x0Eu) { return; }
            R(0x0E) = (uint8_t)(R(0x0E) + 4u);
        }
    }
    R(0x0E) = mm5_angle_to_player(m, x);
    y = free_y(m);
    if (m->carry) { return; }
    R(0x0408u + y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x85u;
    mm5_spawn_at(m, x, y, 0x26u);
    mm5_speed_dir(m, y, R(0x0E), 0x10u);
}

/* $07A394: his throw ($25) to frame 8: at its first tick the crystals, at
 * the fourth his pose back ($24) and on down. */
static void crystal_throw(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 8u) { return; }
    if (O(MM5_O_TIMER, x) == 0u) { crystal_fire(m, x); return; }
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    mm5_anim_set(m, x, 0x24u);
    ++O(MM5_O_FRAME, x);
    handler(m, x, O(MM5_O_VARB, x) != 0u ? 0xA331u : 0xA2FAu);
}

/* $07A359: landed: a pause; then another hop (the short ones: three) or
 * back to the start ($A290). */
static void crystal_land(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    mm5_anim_set(m, x, 0x24u);
    if (O(MM5_O_VARB, x) != 0u) {
        ++O(MM5_O_VARC, x);
        if (O(MM5_O_VARC, x) < 3u) {
            O(MM5_O_FRAME, x) = 1u;
            mm5_face_player(m, x);
            mm5_face_dir(m, x);
            crystal_jump(m, x, 1u);
            return;
        }
    }
    O(MM5_O_VARC, x) = 0u;
    handler(m, x, 0xA290u);
}

static void crystal_landed(Mm5Machine *m, uint8_t x)  /* $07A34A */
{
    O(MM5_O_FRAME, x) = 2u;
    handler(m, x, 0xA359u);
    crystal_land(m, x);
}

/* $07A2FA: the high jump's fall. */
static void crystal_fall(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    O(MM5_O_TIMER, x) = 0u;
    if (mm5_fall(m, x, &y)) { crystal_landed(m, x); return; }
    (void)mm5_move_dir_x_probe(m, x, 0x1Eu);
}

/* $07A2D1: the high jump: rising; falling, the crystals if none are out. */
static void crystal_high(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_ANIM, x) == 0x25u) { crystal_throw(m, x); return; }
    if (!(O(MM5_O_YSPEED, x) & 0x80u)) { crystal_fall(m, x); return; }
    for (y = 0x17u; y >= 7u; --y) {
        if (O(MM5_O_TYPE, y) == 0x84u || O(MM5_O_TYPE, y) == 0x85u) {
            handler(m, x, 0xA2FAu);                     /* $A3B1 */
            return;
        }
    }
    mm5_anim_set(m, x, 0x25u);
}

/* $07A331: a short hop's fall, bouncing off walls, facing him. */
static void crystal_hop_fall(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu, d;
    O(MM5_O_TIMER, x) = 0u;
    if (mm5_fall(m, x, &y)) { crystal_landed(m, x); return; }
    if (mm5_move_dir_x_probe(m, x, 0x1Eu)) { O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u); }
    d = O(MM5_O_DIR, x);                                /* $850B */
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    O(MM5_O_DIR, x) = d;
}

/* $07A30B: a short hop: rising; falling, now and then (a random bit) the
 * aimed crystal. */
static void crystal_hop(Mm5Machine *m, uint8_t x)
{
    unsigned s;
    if (O(MM5_O_ANIM, x) == 0x25u) { crystal_throw(m, x); return; }
    if (O(MM5_O_YSPEED, x) & 0x80u) {
        s = (unsigned)R(0xE6) + R(0xE5) + (O(MM5_O_ANIM, x) >= 0x25u ? 1u : 0u);   /* (the CMP #$25's carry) */
        if (!(s & 1u)) {
            mm5_anim_set(m, x, 0x25u);
            return;
        }
        handler(m, x, 0xA331u);
    }
    crystal_hop_fall(m, x);
}

/* $07A2A2: a jump: high ($A428 row 0) when he is $50 or more away, else a
 * short hop (row 1). */
static void crystal_jump(Mm5Machine *m, uint8_t x, uint8_t y)
{
    O(MM5_O_VARA, x) = 0u;
    O(MM5_O_XSFRAC, x) = RD(0xA430u + y);
    O(MM5_O_XSPEED, x) = RD(0xA432u + y);
    O(MM5_O_YSFRAC, x) = RD(0xA42Cu + y);
    O(MM5_O_YSPEED, x) = RD(0xA42Eu + y);
    handler(m, x, (uint16_t)(RD(0xA428u + y) | (RD(0xA42Au + y) << 8)));
    O(MM5_O_VARB, x) = y;
    if (y != 0u) { crystal_hop(m, x); return; }
    crystal_high(m, x);
}

/* $07A290: standing ($24's frame 0 holds him); then at him. */
static void crystal_man(Mm5Machine *m, uint8_t x)
{
    int c;
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    mm5_face_player(m, x);
    crystal_jump(m, x, mm5_distance_to_player(m, x, &c) >= 0x50u ? 0u : 1u);
}

/* $07A434 (type $84): a crystal, bouncing off the walls, floor and
 * ceiling, $F0 frames; touching him it hurts and goes. */
static void crystal_bounce(Mm5Machine *m, uint8_t x)
{
    if (mm5_move_dir_y_probe(m, x, 0x13u)) {
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu);
    } else {
        uint8_t f = O(MM5_O_FLAGS, x);                  /* $851A */
        int c = mm5_move_dir_x_probe(m, x, 0x1Au);
        O(MM5_O_FLAGS, x) = f;
        if (c) { O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u); }
    }
    if (--O(MM5_O_VARA, x) != 0u) {                    /* $A44B */
        if (mm5_touch(m, x)) { return; }
        if (O(MM5_O_FLASH, 0u) == 0u && R(0x30) < 6u) { mm5_touch_hurt(m, x); }   /* $82B8 */
    }
    mm5_slot_delete(m, x);
}

/* $07A28A (type $85): the aimed crystal. */
static void crystal_aimed(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_y(m, x);
    mm5_move_dir_x(m, x);
}

/* ---- the dispatch ---------------------------------------------------------------- */

typedef void (*Routine)(Mm5Machine *m, uint8_t x);
static const struct { uint8_t bank; uint16_t addr; Routine fn; } k_at[] = {
    { 0x0Au, 0xA2B3u, arrive },
    { 0x0Au, 0xA31Au, arrive_fall },
    { 0x0Au, 0xA33Au, arrive_pose },
    { 0x0Au, 0xA375u, arrive_fill },
    { 0x0Au, 0xA129u, defeat },
    { 0x0Au, 0xA053u, wily_defeat },
    { 0x0Au, 0xA056u, wily_defeat_body },
    { 0x0Au, 0xA000u, press_defeat },
    { 0x0Au, 0xA03Du, press_rise },
    { 0x0Au, 0xA1F8u, capsule_defeat },
    { 0x0Au, 0xA09Cu, wily_defeat_flash },
    { 0x0Au, 0xA0CAu, wily_defeat_wait },
    { 0x0Au, 0xA1C5u, defeat_wait },
    { 0x07u, 0xA290u, crystal_man },
    { 0x07u, 0xA2D1u, crystal_high },
    { 0x07u, 0xA2FAu, crystal_fall },
    { 0x07u, 0xA30Bu, crystal_hop },
    { 0x07u, 0xA331u, crystal_hop_fall },
    { 0x07u, 0xA359u, crystal_land },
    { 0x07u, 0xA434u, crystal_bounce },
    { 0x07u, 0xA28Au, crystal_aimed },
};

int mm5_boss_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    unsigned i;
    for (i = 0u; i < sizeof k_at / sizeof k_at[0]; ++i) {
        if (k_at[i].bank == bank && k_at[i].addr == h) {
            k_at[i].fn(m, x);
            return 0;
        }
    }
    return -1;
}
