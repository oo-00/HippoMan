/* mm1l_objects.c -- MM1's object engine, lifted (docs/MM1_LIFT_PLAN.md, L2):
 * the fixed bank's object helpers (7:C465-C7C4, 7:F516-F6BB), the objects'
 * pass (5:98EA _run_objects), the spawner (7:D896 _find_enemies), the
 * sprite sets' CHR uploads (7:C666, 7:C6C4), the explosions (7:C32A,
 * 7:F841).  Transcribed from the ROM with the lsmmega disassembly's names,
 * cited by bank:address. */
#include "core/mm1l_engine.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

void mm1l_run_enemies_ai(Mm1lMachine *m, uint8_t x);     /* mm1l_enemies.c, 5:AA29 */

/* ---- the fixed bank's helpers ------------------------------------------------ */

/* 7:C576 _check_object: the first slot from *x with y $F8 (free): carry
 * clear, *x it; else carry set (*x = $20's end). */
int mm1l_check_object(Mm1lMachine *m, uint8_t *x)
{
    uint8_t i = *x;
    for (;;) {
        if (R(A_OBJ_Y + i) == 0xF8u) { *x = i; return 0; }
        ++i;
        if (i == R(Z_SPRITES_PTR)) { *x = i; return 1; }
    }
}

/* 7:C586 _check_object_type: the first slot from *x with pointer A that
 * is not free: carry clear. */
int mm1l_check_object_type(Mm1lMachine *m, uint8_t a, uint8_t *x)
{
    uint8_t i = *x;
    for (;;) {
        if (a == R(A_OBJ_POINTER + i) && R(A_OBJ_Y + i) != 0xF8u) { *x = i; return 0; }
        ++i;
        if (i == R(Z_SPRITES_PTR)) { *x = i; return 1; }
    }
}

/* 7:F516 _check_enemies: the first enemy slot from *x of id $0C that is
 * not free: carry clear (else carry set at $20). */
int mm1l_check_enemies(Mm1lMachine *m, uint8_t *x)
{
    uint8_t i = *x;
    for (;;) {
        if (R(A_OBJ_POINTER + i) == 0xFFu && R(0x0C) == R(A_OBJ_ID + i) && R(A_OBJ_Y + i) != 0xF8u) {
            *x = i;
            return 0;
        }
        ++i;
        if (i >= 0x20u) { *x = i; return 1; }
    }
}

void mm1l_object_speed_init(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    R(A_OBJ_Y_SPEED_FRAC + x) = RD(0xF54Cu + y);
    R(A_OBJ_Y_SPEED + x) = RD(0xF54Du + y);
    R(A_OBJ_X_SPEED_FRAC + x) = RD(0xF54Eu + y);
    R(A_OBJ_X_SPEED + x) = RD(0xF54Fu + y);
}

/* 7:F67B _generate_object_common: enemy id A in slot X, at slot $2F's
 * place, facing its way. */
void mm1l_generate_object_common(Mm1lMachine *m, uint8_t a, uint8_t x)
{
    uint8_t y = R(Z_OBJ_RAM_INDEX);
    R(A_OBJ_ID + x) = a;
    R(A_OBJ_POINTER + x) = 0xFFu;
    R(A_OBJ_Y + x) = R(A_OBJ_Y + y);
    R(A_OBJ_X + x) = R(A_OBJ_X + y);
    R(A_OBJ_SCREEN + x) = R(A_OBJ_SCREEN + y);
    R(A_OBJ_FLAG + x) = (uint8_t)((R(A_OBJ_FLAG + y) & F_RIGHT) | F_COLLIDE_MM);
    R(A_OBJ_HP + x) = 0x14u;
    R(A_OBJ_FRAMESET + x) = 0u;
    R(A_OBJ_TIMER + x) = 0u;
    R(A_OBJ_FROZEN + x) = 0u;
    if (x >= 0x10u) { R(A_TRACK_QUEUE + x) = 0u; }
}

/* 7:F663 _generate_object: enemy id A in a free slot from $10 (an enemy
 * bullet's sound): carry clear, *x the slot. */
int mm1l_generate_object(Mm1lMachine *m, uint8_t a, uint8_t *x)
{
    if (a == 0x1Au || a == 0x2Du) { mm1l_track_queue(m, 0x15u); }   /* track_enemy_bullet */
    *x = 0x10u;
    if (mm1l_check_object(m, x)) { return 1; }
    mm1l_generate_object_common(m, a, *x);
    return 0;
}

/* 7:F63B _enemies_face_to_megaman: slot X turned to Mega Man; returns
 * the x distance. */
uint8_t mm1l_enemies_face_to_megaman(Mm1lMachine *m, uint8_t x)
{
    unsigned s;
    uint8_t d;
    R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) & (uint8_t)~F_RIGHT);
    if (m->wide_spawn) {                               /* (wide spawn: 16-bit, a distance past $FF held at $FF) */
        long dd = ((long)R(A_OBJ_SCREEN) * 256L + R(A_OBJ_X)) - ((long)R(A_OBJ_SCREEN + x) * 256L + R(A_OBJ_X + x));
        if (dd < 0) { return dd < -0xFFL ? 0xFFu : (uint8_t)-dd; }
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | F_RIGHT);
        return dd > 0xFFL ? 0xFFu : (uint8_t)dd;
    }
    s = (unsigned)R(A_OBJ_X) - R(A_OBJ_X + x);
    d = (uint8_t)s;
    s = (unsigned)R(A_OBJ_SCREEN) - R(A_OBJ_SCREEN + x) - ((s >> 8) & 1u);
    if (s >> 8) { return (uint8_t)((uint8_t)~d + 1u); }
    R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | F_RIGHT);
    return d;
}

/* 7:C5A0 _random_integer: $46 mod A. */
uint8_t mm1l_random_integer(Mm1lMachine *m, uint8_t a)
{
    unsigned v = R(Z_RANDOM);
    R(Z_RANDOM_INT) = a;
    while (v >= a) { v -= a; }
    return (uint8_t)v;
}

void mm1l_short_frozen(Mm1lMachine *m)
{
    uint8_t x;
    for (x = 1u; x != 0x20u; ++x) {
        if (R(A_OBJ_Y + x) != 0xF8u) { ++R(A_OBJ_FROZEN + x); }
    }
}

void mm1l_unfrozen(Mm1lMachine *m)
{
    int x;
    for (x = 0x1F; x >= 0; --x) {
        if (R(A_OBJ_FROZEN + (unsigned)x) != 0u) { --R(A_OBJ_FROZEN + (unsigned)x); }
    }
}

void mm1l_sprites_timer(Mm1lMachine *m, uint8_t a)
{
    R(Z_TIMER) = a;
    do {
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
}

void mm1l_clear_timer(Mm1lMachine *m, uint8_t a)
{
    R(Z_TIMER) = a;
    do {
        ++R(A_OBJ_FROZEN);
        mm1l_short_frozen(m);
        mm1l_sprites(m);
        mm1l_unfrozen(m);
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
    R(A_OBJ_FROZEN) = 0u;
}

void mm1l_init_sprites_index(Mm1lMachine *m)
{
    mm1l_bankswitch_stage(m);
    R(Z_SPRITES_TILES_PAL) = RD(0x8D40u + R(A_OBJ_SCREEN));
    mm1l_bankswitch_05(m);
}

/* 7:C6C4 _sprites_tiles_set: step $59 of the room's sprite set (the
 * stage's $8D80 + $7A): a 32-byte CHR upload ($0380: through the NMI), or
 * at step 5 its sprite palettes. */
void mm1l_sprites_tiles_set(Mm1lMachine *m)
{
    uint8_t a = R(Z_TILES_ADDRESS), x, y;
    int i;
    if (a == 0x29u) { return; }
    ++R(Z_TILES_ADDRESS);
    mm1l_bankswitch_stage(m);
    for (i = 0; i < 3; ++i) {
        R(A_OBJ_PPU_ADDR + 1u) = (uint8_t)((R(A_OBJ_PPU_ADDR + 1u) >> 1) | (a & 1u) << 7);
        a = (uint8_t)(a >> 1);
    }
    R(A_OBJ_PPU_ADDR) = (uint8_t)(a + 8u);
    x = (uint8_t)(a + R(Z_SPRITES_TILES_PAL));
    if (a != 5u) {
        mm1l_tiles_address(m, RD(0x8D80u + x));
        R(A_OBJ_PPU_ADDR + 1u) = (uint8_t)(R(A_OBJ_PPU_ADDR + 1u) & 0xE0u);
        R(0x04) = R(A_OBJ_PPU_ADDR + 1u);
        for (i = 0x1F; i >= 0; --i) {
            R(A_OBJ_PPU_DATA + (unsigned)i) = RD((uint16_t)((R(0x04) | R(0x05) << 8) + (unsigned)i));
        }
        R(Z_OBJ_TILES_SIZE) = 0x20u;
        mm1l_bankswitch_05(m);
        return;
    }
    y = 0u;
    for (;;) {
        R(A_OBJ_PAL + 9u + y) = RD(0x8D80u + x);
        ++x;
        ++y;
        if (y == 7u) { break; }
        if (y == 3u) { ++y; }
    }
    mm1l_update_object_palette(m);
    mm1l_bankswitch_05(m);
}

/* 7:D440 _score_addition: $05's two digits (tens of thousands... as the
 * score's digits 2 and 3) added to the score, carried up. */
void mm1l_score_addition(Mm1lMachine *m)
{
    uint8_t x, c = 0u;
    R(0x4A) = (uint8_t)(R(0x05) & 0x0Fu);
    R(0x4B) = (uint8_t)(R(0x05) >> 4);
    R(0x4C) = 0u;
    R(0x4D) = 0u;
    R(0x4E) = 0u;
    for (x = 0u; x < 5u; ++x) {
        uint8_t a = (uint8_t)(R(Z_SCORE + 2u + x) + R(0x4Au + x) + c);
        c = 0u;
        if (a >= 10u) { a = (uint8_t)(a - 10u); c = 1u; }
        R(Z_SCORE + 2u + x) = a;
    }
}

/* ---- the spawner (7:D896) ------------------------------------------------------ */

/* 7:C666 _spawn_tiles: 16 bytes of CHR a frame (16 frames) for a record
 * $FF's set ($C6B0 + $01: its PPU page and source), through the NMI; the
 * bank register put back (not $42). */
void mm1l_spawn_tiles(Mm1lMachine *m)
{
    uint8_t bank = R(Z_BANK), keep04, keep05, x;
    int y;
    if (R(Z_SPAWN_TILES_SIZE) == 0u) {
        R(Z_SPAWN_TILES_INDEX) = R(0x01);
        R(Z_SPAWN_TILES_SIZE) = 0x10u;
    }
    keep04 = R(0x04);
    keep05 = R(0x05);
    --R(Z_SPAWN_TILES_SIZE);
    x = R(Z_SPAWN_TILES_INDEX);
    R(A_OBJ_PPU_ADDR) = RD(0xC6B0u + x);
    mm1l_tiles_address(m, RD(0xC6B1u + x));
    R(0x04) = (uint8_t)(R(Z_SPAWN_TILES_SIZE) << 4);
    R(A_OBJ_PPU_ADDR + 1u) = R(0x04);
    for (y = 0x0F; y >= 0; --y) {
        R(A_OBJ_PPU_DATA + (unsigned)y) = RD((uint16_t)((R(0x04) | R(0x05) << 8) + (unsigned)y));
    }
    R(Z_OBJ_TILES_SIZE) = 0x10u;
    R(0x05) = keep05;
    R(0x04) = keep04;
    mm1l_wr(m, (uint16_t)(0xC000u + bank), bank);
}

static void check_special_enemies(Mm1lMachine *m);

/* 7:DA64 _run_special_enemies: a record with y $FF starts a timed group
 * (Bunby Helis, Big Eyes, Watchers, fireballs) or the track platforms. */
static int run_special_enemies(Mm1lMachine *m, uint8_t x)
{
    uint8_t keep = x;
    R(Z_SPECIAL_ENEMIES) = 0u;
    if (R(0x02) == 0x2Cu) {                            /* 7:DA86: the track platforms (Guts Man's three, Wily 4's) */
        uint8_t y;
        if (R(Z_STAGE) == 5u) {
            R(0x0C) = 0u;
            R(0x0D) = 2u;
        } else {
            R(0x0C) = 0x15u;
            R(0x0D) = 0u;
        }
        do {
            uint8_t s;
            (void)mm1l_generate_object(m, 0x2Cu, &s);  /* (no slot: the ROM writes on at $20) */
            y = R(0x0C);
            R(Z_ENEMIES_THREAD - 0x10u + s) = RD(0xDAECu + y);
            R(A_OBJ_FLAG + s) = F_INVISIBLE;
            R(A_OBJ_X + s) = RD(0xDAE6u + y);
            R(A_OBJ_SCREEN + s) = RD(0xDAE7u + y);
            R(A_OBJ_Y + s) = RD(0xDAE8u + y);
            R(A_OBJ_TIMER + s) = RD(0xDAE9u + y);
            R(A_OBJ_Y_SPEED_FRAC + s) = RD(0xDAEAu + y);
            R(A_OBJ_HP + s) = RD(0xDAEBu + y);
            R(0x0C) = (uint8_t)(y + 7u);
            R(A_OBJ_X_SPEED_FRAC + s) = 0u;
            R(A_OBJ_X_SPEED + s) = 1u;
        } while (!(--R(0x0D) & 0x80u));
        return y;                                      /* (Y: the table's last offset, not $03 -- the ROM's) */
    }
    R(Z_SPECIAL_ENEMIES_ID) = R(0x02);
    x = 1u;
    if (R(0x02) == 6u) {
        x = 0x7Eu;
        R(Z_SPECIAL_ENEMIES) = 4u;
    }
    R(Z_SPECIAL_ENEMIES_TIMER) = x;
    check_special_enemies(m);
    (void)keep;
    return -1;
}

/* 7:D9E0 _update_special_enemies: slot X made enemy $02 at screen $05, x
 * $00, y $01 (its default flags, speed, delay: bank 6's $A380/$A3C6/$A40C). */
static int update_special_enemies(Mm1lMachine *m, uint8_t x)
{
    uint8_t y;
    R(A_OBJ_POINTER + x) = 0xFFu;
    R(A_OBJ_ID + x) = R(0x02);
    R(A_OBJ_SCREEN + x) = R(0x05);
    R(A_OBJ_X + x) = R(0x00);
    if (R(0x01) == 0xFFu) { return run_special_enemies(m, x); }
    R(A_OBJ_Y + x) = R(0x01);
    y = R(0x02);
    R(A_OBJ_FLAG + x) = RD(0xA380u + y);
    mm1l_object_speed_init(m, x, RD(0xA3C6u + y));
    R(A_OBJ_TIMER + x) = RD(0xA40Cu + y);
    R(A_OBJ_HP + x) = 0x14u;
    R(A_OBJ_FRAMESET + x) = 0u;
    R(A_OBJ_FROZEN + x) = 0u;
    R(A_OBJ_Y_FRAC + x) = 0u;
    R(A_OBJ_X_FRAC + x) = 0u;
    R(A_HITTING_THREAD - 0x10u + x) = 0u;
    return -1;
}

/* 7:DB02 _check_special_enemies: the group's next member when its timer
 * runs out ($DB57's lists: timer, x on the camera, y). */
static void check_special_enemies(Mm1lMachine *m)
{
    uint8_t x = 0x10u, y;
    uint16_t list;
    int i;
    if (--R(Z_SPECIAL_ENEMIES_TIMER) != 0u) { return; }
    if (mm1l_check_object(m, &x)) { return; }
    R(0x02) = R(Z_SPECIAL_ENEMIES_ID);
    for (i = 3; i >= 0; --i) {
        if (R(0x02) == RD(0xDB53u + (unsigned)i)) { break; }
    }
    y = (uint8_t)((uint8_t)i << 1);
    list = RD16(0xDB57u + y);
    R(0x04) = (uint8_t)(list & 0xFFu);
    R(0x05) = (uint8_t)(list >> 8);
    y = R(Z_SPECIAL_ENEMIES);
    R(Z_SPECIAL_ENEMIES_TIMER) = RD(list + y);
    ++y;
    R(0x00) = RD(list + y);
    ++y;
    R(0x01) = RD(list + y);
    ++y;
    R(Z_SPECIAL_ENEMIES) = y;
    {
        unsigned s = (unsigned)R(Z_SCREEN_X) + R(0x00);
        R(0x00) = (uint8_t)s;
        R(0x05) = (uint8_t)(R(Z_SCREEN) + (s >> 8));
    }
    (void)update_special_enemies(m, x);
    if (R(Z_SPECIAL_ENEMIES_TIMER) == 0u) { R(Z_SPECIAL_ENEMIES) = 0u; }
}

/* 7:DA32 _tiles_spawning: a record with y $FE wakes the waiting enemies of
 * its id (Big Eye's delay, Crazy Razy's head). */
static void tiles_spawning(Mm1lMachine *m)
{
    uint8_t x = 0x10u;
    R(0x0C) = R(0x02);
    while (!mm1l_check_enemies(m, &x)) {
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | 0x08u);
        if (R(0x02) == 0x1Fu || R(0x02) == 0x09u) {
            if (R(0x02) == 0x09u) { R(A_OBJ_TIMER + x) = 0x40u; }
            R(A_OBJ_Y_SPEED + x) = 4u;
            R(A_OBJ_Y_SPEED_FRAC + x) = 0u;
        }
        ++x;
    }
}

/* 7:D9AD _check_spawn_tiles: record X (id A, x $00, y $01): a CHR set
 * ($FF), a wake-up ($FE y), or the enemy made -- once while its record's
 * thread lives ($7B-$8A). */
static uint8_t check_spawn_tiles(Mm1lMachine *m, uint8_t a, uint8_t x, uint8_t y)
{
    int i;
    R(0x02) = a;
    R(0x03) = y;
    if (a == 0xFFu) { mm1l_spawn_tiles(m); return y; }
    R(0x0C) = x;
    if (R(0x01) == 0xFEu) { tiles_spawning(m); return y; }
    for (i = 0x0F; i >= 0; --i) {
        if (x == R(Z_ENEMIES_THREAD + (unsigned)i)) { return y; }
    }
    x = 0x10u;
    if (mm1l_check_object(m, &x)) { return y; }
    R(Z_ENEMIES_THREAD - 0x10u + x) = R(0x0C);
    i = update_special_enemies(m, x);
    return i >= 0 ? (uint8_t)i : y;
}

/* 7:D989 _find_next_objects_set_pointers: record A of the stage's list
 * (bank 6's $A452 by stage, 4 bytes each: screen, x, y, id) into $06. */
static uint16_t objects_set(Mm1lMachine *m, uint8_t a)
{
    unsigned s;
    uint8_t x = (uint8_t)(R(Z_STAGE) << 1);
    R(0x07) = (uint8_t)((R(0x00) << 2) | (a >> 6));
    s = (unsigned)(uint8_t)(a << 2) + RD(0xA452u + x);
    R(0x06) = (uint8_t)s;
    R(0x07) = (uint8_t)((R(0x07) & 3u) + RD(0xA453u + x) + (s >> 8));
    return (uint16_t)(R(0x06) | R(0x07) << 8);
}

/* ---- wide spawn (docs/WIDESCREEN_PLAN.md §5) ------------------------------------ */

long mm1l_wide_sx(const Mm1lMachine *m, uint8_t x)
{
    return ((long)R(A_OBJ_SCREEN + x) * 256L + R(A_OBJ_X + x)) - ((long)R(Z_SCREEN) * 256L + R(Z_SCREEN_X));
}

int mm1l_wide_off(const Mm1lMachine *m, uint8_t x)
{
    long d = mm1l_wide_sx(m, x);
    return d < -(long)m->wide_spawn || d >= 256L + m->wide_spawn;
}

/* The spawner's edges with wide spawn: the camera's left (cam - W) and
 * right (cam + $FF + W), 16-bit, held to the room ($27 .. $28's last
 * pixel) so no record of a room beyond is reached. */
static long wide_edge_left(const Mm1lMachine *m)
{
    long e = (long)R(Z_SCREEN) * 256L + R(Z_SCREEN_X) - m->wide_spawn, lo = (long)R(Z_END_LEFT) * 256L;
    return e < lo ? lo : e;
}

static long wide_edge_right(const Mm1lMachine *m)
{
    long e = (long)R(Z_SCREEN) * 256L + R(Z_SCREEN_X) + 0xFFL + m->wide_spawn;
    long hi = (long)R(Z_END_RIGHT) * 256L + 0xFFL;
    return e > hi ? hi : e;
}

/* 7:D896 _find_enemies, wide spawn's: the same walks, the edges W out. */
static void find_enemies_wide(Mm1lMachine *m)
{
    uint16_t p;
    uint8_t y;
    long el = wide_edge_left(m), er = wide_edge_right(m);
    if (R(Z_OBJ_SCROLL_FLAG) & 0xFEu) {
        /* @right */
        R(0x04) = (uint8_t)er;
        R(0x05) = (uint8_t)(er >> 8);
        p = objects_set(m, R(Z_ENEMIES_INDEX));
        y = 0u;
        for (;;) {
            uint8_t a;
            if ((long)RD(p + y) * 256L + RD(p + (uint8_t)(y + 1u)) > er) { break; }
            ++y;
            R(0x00) = RD(p + y);
            ++y;
            R(0x01) = RD(p + y);
            ++y;
            a = RD(p + y);
            ++y;
            y = check_spawn_tiles(m, a, R(Z_ENEMIES_INDEX), y);
            if (++R(Z_ENEMIES_INDEX) == 0u) { break; }
        }
        p = objects_set(m, (uint8_t)(R(Z_UPDATE_OBJ_PAL) + 1u));
        y = 0u;
        for (;;) {
            if ((long)RD(p + y) * 256L + RD(p + (uint8_t)(y + 1u)) > el) { break; }
            y = (uint8_t)(y + 4u);
            if (++R(Z_UPDATE_OBJ_PAL) == 0u) { break; }
        }
        mm1l_bankswitch_05(m);
        return;
    }
    /* @left */
    R(0x04) = (uint8_t)el;
    R(0x05) = (uint8_t)(el >> 8);
    for (;;) {
        uint8_t a;
        if (R(Z_UPDATE_OBJ_PAL) == 0xFFu) { break; }
        p = objects_set(m, R(Z_UPDATE_OBJ_PAL));
        if ((long)RD(p) * 256L + RD(p + 1u) < el) { break; }
        R(0x00) = RD(p + 1u);
        R(0x01) = RD(p + 2u);
        a = RD(p + 3u);
        (void)check_spawn_tiles(m, a, R(Z_UPDATE_OBJ_PAL), 4u);
        --R(Z_UPDATE_OBJ_PAL);
    }
    R(0x04) = (uint8_t)er;
    R(0x05) = (uint8_t)(er >> 8);
    for (;;) {
        if (R(Z_ENEMIES_INDEX) == 0u) { break; }
        p = objects_set(m, (uint8_t)(R(Z_ENEMIES_INDEX) - 1u));
        if ((long)RD(p) * 256L + RD(p + 1u) <= er) { break; }
        if (--R(Z_ENEMIES_INDEX) == 0u) { break; }
    }
    mm1l_bankswitch_05(m);
}

/* 7:D896 _find_enemies: no enemies with a boss; the timed group, a CHR
 * set being uploaded; then (after the camera moved, $8D bit 0) the records
 * the camera's right edge reached (right: $8C up) or its left edge
 * (left: $8B down), each made or not by 7:D9AD. */
void mm1l_find_enemies(Mm1lMachine *m)
{
    uint16_t p;
    uint8_t y;
    if (R(Z_BOSS_AI) != 0u) { return; }
    mm1l_wr(m, 0xC006u, 6u);
    mm1l_lag_object(m, 0xFEu);                         /* (a lag NMI at 7:D8A0, before $42 is set: the bank
                                                          back to $42's, 5 -- the ROM reads bank 5 on) */
    R(Z_BANK) = 6u;
    if (R(Z_SPECIAL_ENEMIES) != 0u) { check_special_enemies(m); }
    if (R(Z_SPAWN_TILES_SIZE) != 0u) { mm1l_spawn_tiles(m); }
    if (!(R(Z_OBJ_SCROLL_FLAG) & 1u)) { return; }
    if (m->wide_spawn) { find_enemies_wide(m); return; }   /* (wide spawn: the edges W out) */
    if (R(Z_OBJ_SCROLL_FLAG) & 0xFEu) {
        /* @right: the camera's right edge */
        unsigned s = (unsigned)R(Z_SCREEN_X) + 0xFFu;
        R(0x04) = (uint8_t)s;
        R(0x05) = (uint8_t)(R(Z_SCREEN) + (s >> 8));
        p = objects_set(m, R(Z_ENEMIES_INDEX));
        y = 0u;
        for (;;) {
            uint8_t a = RD(p + y);
            if (a >= R(0x05)) {
                if (a != R(0x05)) { break; }
                a = RD(p + (uint8_t)(y + 1u));
                if (a != R(0x04) && a >= R(0x04)) { break; }
            }
            ++y;
            R(0x00) = RD(p + y);
            ++y;
            R(0x01) = RD(p + y);
            ++y;
            a = RD(p + y);
            ++y;
            y = check_spawn_tiles(m, a, R(Z_ENEMIES_INDEX), y);
            if (++R(Z_ENEMIES_INDEX) == 0u) { break; }
        }
        p = objects_set(m, (uint8_t)(R(Z_UPDATE_OBJ_PAL) + 1u));
        y = 0u;
        for (;;) {
            uint8_t a = RD(p + y);
            if (a >= R(Z_SCREEN)) {
                if (a != R(Z_SCREEN)) { break; }
                a = RD(p + (uint8_t)(y + 1u));
                if (a >= R(Z_SCREEN_X) && a != R(Z_SCREEN_X)) { break; }
            }
            y = (uint8_t)(y + 4u);
            if (++R(Z_UPDATE_OBJ_PAL) == 0u) { break; }
        }
        mm1l_bankswitch_05(m);
        return;
    }
    /* @left: the camera's left edge */
    R(0x05) = R(Z_SCREEN);
    R(0x04) = R(Z_SCREEN_X);
    for (;;) {
        uint8_t a;
        if (R(Z_UPDATE_OBJ_PAL) == 0xFFu) { break; }
        p = objects_set(m, R(Z_UPDATE_OBJ_PAL));
        y = 0u;
        a = RD(p);
        if (a < R(Z_SCREEN)) { break; }
        if (a == R(Z_SCREEN) && RD(p + 1u) < R(Z_SCREEN_X)) { break; }
        R(0x00) = RD(p + 1u);
        R(0x01) = RD(p + 2u);
        a = RD(p + 3u);
        (void)check_spawn_tiles(m, a, R(Z_UPDATE_OBJ_PAL), 4u);
        --R(Z_UPDATE_OBJ_PAL);
    }
    {
        unsigned s = (unsigned)R(Z_SCREEN_X) + 0xFFu;
        R(0x04) = (uint8_t)s;
        R(0x05) = (uint8_t)(R(Z_SCREEN) + (s >> 8));
    }
    for (;;) {
        uint8_t a;
        if (R(Z_ENEMIES_INDEX) == 0u) { break; }
        p = objects_set(m, (uint8_t)(R(Z_ENEMIES_INDEX) - 1u));
        a = RD(p);
        if (a < R(0x05)) { break; }
        if (a == R(0x05)) {
            a = RD(p + 1u);
            if (a <= R(0x04)) { break; }
        }
        if (--R(Z_ENEMIES_INDEX) == 0u) { break; }
    }
    mm1l_bankswitch_05(m);
}

/* ---- the objects' pass (5:98EA) -------------------------------------------------- */

/* 5:98EA _run_objects: slots 2 up (weapons, items, the pieces): enemies
 * to their routines; the others moved (unless frozen), off the camera's
 * screen or hitting the map (5:9996's table by pointer: hidden, or kept). */
void mm1l_run_objects(Mm1lMachine *m)
{
    R(Z_FOOT_HOLDER_INDEX) = 0u;
    R(Z_OBJ_RAM_INDEX) = 2u;
    for (;;) {
        uint8_t x = R(Z_OBJ_RAM_INDEX), hit, i;
        uint16_t h;
        if (R(A_OBJ_Y + x) == 0xF8u) { goto done; }
        if (R(A_OBJ_POINTER + x) == 0xFFu) {
            mm1l_run_enemies_ai(m, x);
            goto done;
        }
        if (R(A_OBJ_FROZEN + x) != 0u) { goto not_hitting; }
        if (R(A_OBJ_FLAG + x) & 0x80u) { hit = 5u; goto run_hit; }
    remove_done:                                       /* 5:991C _run_remove_objects_hitting_done */
        if ((R(A_OBJ_FLAG + x) & 0x08u) && R(A_OBJ_FRAMESET + x) == 0u) { hit = 0u; goto run_hit; }
        R(Z_TSA_PTRS) = 0u;
        R(Z_TSA_PTRS + 1u) = 0u;
        if (R(A_OBJ_FLAG + x) & F_RIGHT) {
            mm1l_bosses_rightward(m, R(Z_OBJ_RAM_INDEX));   /* 5:9DEF _objects_rightward */
        } else {
            mm1l_bosses_leftward(m, R(Z_OBJ_RAM_INDEX));    /* 5:9E6D _objects_leftward */
        }
        mm1l_objects_screen_moving_done(m);
        x = R(Z_OBJ_RAM_INDEX);
    not_hitting:                                       /* 5:9946 _run_objects_not_hitting_common */
        if (m->wide_spawn) {                           /* (wide spawn: off the view's [-W, 256 + W)) */
            if (mm1l_wide_off(m, x)) { hit = 1u; goto run_hit; }
        } else {
            unsigned s = (unsigned)R(A_OBJ_X + x) - R(Z_SCREEN_X);
            if ((uint8_t)(R(A_OBJ_SCREEN + x) - R(Z_SCREEN) - ((s >> 8) & 1u)) != 0u) { hit = 1u; goto run_hit; }
        }
        if (R(A_OBJ_FROZEN + x) != 0u) { goto done; }
        if (R(Z_TSA_PTRS) != 0u) { hit = 3u; goto run_hit; }
    run_ycoord:                                        /* 5:9966 _run_objects_ycoord */
        if ((R(A_OBJ_FLAG + x) & (F_COLLIDE_MAP | F_TEMPORARY)) == 0u) {
            if (mm1l_objects_run_ycoord(m, x)) { hit = 4u; goto run_hit; }
            R(A_OBJ_Y_FRAC + x) = R(Z_OBJ_Y_SPEED);
            R(A_OBJ_Y + x) = R(Z_OBJ_Y);
            goto done;
        }
        (void)mm1l_objects_vertical_moving(m);
        if (R(Z_TSA_PTRS + 1u) == 0u) { goto done; }
        hit = 4u;
    run_hit:
        /* 5:9996 _run_hit_objects: the handler by pointer ($99BB: 16 of 3 bytes; else the first) */
        R(Z_HIT_ATTR) = hit;
        x = R(Z_OBJ_RAM_INDEX);
        i = 0x2Du;
        for (;;) {
            if (R(A_OBJ_POINTER + x) == RD(0x99BBu + i)) { break; }
            if (i < 3u) { i = 0u; break; }
            i = (uint8_t)(i - 3u);
        }
        h = RD16(0x99BCu + i);
        R(0x04) = (uint8_t)(h & 0xFFu);
        R(0x05) = (uint8_t)(h >> 8);
        switch (h) {
        case 0x99EBu:                                  /* _run_objects_invincibility: hidden, or the hit's flag off */
            if (R(Z_HIT_ATTR) == 5u) { goto remove_hitting; }
            goto hidden;
        case 0x9A06u:                                  /* _run_objects_gutsman_guts_block: in four */
            if (x == 5u) { goto super_arm_guts_block; }
            --R(Z_BOSS_MOVE_TIMER);
            if (R(A_OBJ_FLAG + x) & 0x08u) { goto hidden; }
            R(0x01) = R(A_OBJ_SCREEN + x);
            R(0x00) = R(A_OBJ_X + x);
            R(0x03) = R(A_OBJ_Y + x);
            R(0x02) = (uint8_t)((R(A_OBJ_FLAG + x) & F_RIGHT) | F_COLLIDE_MM);
            R(A_OBJ_Y + x) = 0xF8u;
            for (i = 0u; i != 4u; ++i) {
                uint8_t s = 0x10u;
                R(0x0C) = i;
                (void)mm1l_check_object(m, &s);        /* (no check: the ROM's) */
                mm1l_special_blockset_fragment(m, s, i);
                i = R(0x0C);
            }
            goto done;
        case 0x9A49u:                                  /* _run_objects_fireman_fire_storm: on the ground, on */
            if (R(Z_HIT_ATTR) == 5u) { goto remove_hitting; }
            ++R(A_OBJ_POINTER + x);
            R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) & (uint8_t)~0x08u);
            mm1l_write_special_xspeed(m, x);
            mm1l_track_queue(m, 0x2Du);                /* track_fireman_move */
            goto done;
        case 0x9A6Au:                                  /* _run_objects_bombman_hyper_bomb: it bursts */
            --R(Z_BOSS_MOVE_TIMER);
            if (R(Z_BOSS_AI) < 5u) { goto hidden; }
            R(0x0C) = 0x0Bu;
            R(0x0D) = 0x39u;
            R(0x0E) = 0x0Au;
            (void)mm1l_create_explosion_object_common(m, x);
            for (;;) {
                uint8_t s = 0x10u;
                (void)mm1l_check_object(m, &s);
                if (!mm1l_create_explosion_object(m, s, R(Z_OBJ_RAM_INDEX))) { break; }
            }
            mm1l_track_queue(m, 0x12u);                /* track_explosion */
            goto done;
        case 0x9A9Du: {                                /* _run_objects_elecman_thunder_beam: its next piece */
            uint8_t y;
            unsigned c;
            if (R(Z_HIT_ATTR) == 5u) { goto remove_hitting; }
            if (R(Z_HIT_ATTR) != 0u) { goto beam_out; }
            y = (uint8_t)(R(A_OBJ_POINTER + x) - 0x4Cu);
            if (R(A_OBJ_FLAG + x) & F_RIGHT) {
                c = (unsigned)R(A_OBJ_X_FRAC + x) + 0x50u;
                R(A_OBJ_X_FRAC + x) = (uint8_t)c;
                c = (unsigned)R(A_OBJ_X + x) + RD(0x9AF4u + y) + (c >> 8);
                if (c >> 8) { goto beam_out; }
            } else {
                c = (unsigned)R(A_OBJ_X + x) - RD(0x9AF4u + y);
                if (c >> 8) { goto beam_out; }
            }
            R(A_OBJ_X + x) = (uint8_t)c;
            R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + RD(0x9AFCu + y));
            R(A_OBJ_POINTER + x) = RD(0x9B04u + y);
            goto done;
        beam_out:
            --R(Z_BOSS_MOVE_TIMER);
            goto hidden;
        }
        case 0x9B0Cu:                                  /* _run_objects_bombman_hyper_bomb_explosion */
            if (R(Z_HIT_ATTR) != 0u) { goto hidden; }
            R(A_OBJ_POINTER + x) = 0x54u;
            goto done;
        case 0x9B18u:                                  /* _run_objects_hyper_bomb */
            goto hidden;
        case 0x9B1Bu:
        super_arm_guts_block:                          /* _run_objects_super_arm_guts_block */
            if (R(A_OBJ_FLAG + x) & F_INVISIBLE) { goto done; }   /* 5:9B64 _..._invisible */
            if (R(Z_HIT_ATTR) == 4u) {
                if (R(Z_TSA_PTRS + 1u) != 0xFFu) { goto block_on_screen; }
                if (R(A_OBJ_Y_SPEED + x) & 0x80u) { goto hidden; }   /* (5:9B5F's: as 5:99FC) */
                goto throw_on_top_done;
            }
            if (R(Z_HIT_ATTR) != 3u) {                 /* 5:9B47 _..._not_throw_on_top */
                goto hidden;                           /* 5:9B5F _run_objects_super_arm_guts_block_hidden */
            }
        block_on_screen:                               /* 5:9B4B _run_objects_super_arm_guts_block_on_screen */
            if (R(A_OBJ_Y + x) >= 0xE0u) {
                R(A_OBJ_Y + x) = 4u;
                goto throw_on_top_done;
            }
            mm1l_super_arm_collision_common(m, x);
            goto done;
        case 0x9B67u:                                  /* _run_objects_weapon_hyper_bomb: bounces */
            if (R(Z_HIT_ATTR) == 4u) {
                if (R(Z_TSA_PTRS + 1u) != 0xFFu) {     /* @normal_collision */
                    uint8_t a;
                    if (!(R(A_OBJ_Y_SPEED + x) & 0x80u)) {
                        R(A_OBJ_Y_SPEED + x) = 0xFFu;
                        R(A_OBJ_Y_SPEED_FRAC + x) = 0x40u;
                        goto done;
                    }
                    a = R(0x62);                       /* zhyper_bomb_ycoord_speed */
                    if (a != 0u) { --R(0x62); }
                    R(A_OBJ_Y_SPEED + x) = a;
                    R(A_OBJ_Y_SPEED_FRAC + x) = a;
                    {
                        uint8_t c = (uint8_t)(R(A_OBJ_X_SPEED + x) & 1u);
                        R(A_OBJ_X_SPEED + x) = (uint8_t)(R(A_OBJ_X_SPEED + x) >> 1);
                        R(A_OBJ_X_SPEED_FRAC + x) = (uint8_t)((R(A_OBJ_X_SPEED_FRAC + x) >> 1) | (c << 7));
                    }
                    goto done;
                }
                if (R(A_OBJ_Y_SPEED + x) & 0x80u) { goto hidden; }
                R(A_OBJ_Y + x) = 4u;
                goto throw_on_top_done;
            }
            if (R(Z_HIT_ATTR) != 3u) { goto hidden; }
            if (R(A_OBJ_Y + x) >= 0xF0u) {
                R(A_OBJ_Y + x) = 4u;
                goto throw_on_top_done;
            }
            goto run_ycoord;
        default:
            mm1l_fault(m, MM1L_BANK_ADDR(5, h));
            goto done;
        }
    throw_on_top_done:                                 /* 5:9B33: falling from the top */
        {
            unsigned c = (unsigned)R(A_OBJ_Y_SPEED_FRAC + x) - 0x40u;
            R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)c;
            R(A_OBJ_Y_SPEED + x) = (uint8_t)(R(A_OBJ_Y_SPEED + x) - ((c >> 8) & 1u));
        }
        goto done;
    remove_hitting:                                    /* 5:99F1 _run_remove_objects_hitting */
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) & 0x7Fu);
        goto remove_done;
    hidden:                                            /* 5:99FC _run_objects_hidden */
        R(A_OBJ_Y + R(Z_OBJ_RAM_INDEX)) = 0xF8u;
    done:                                              /* 5:998A _run_objects_done */
        mm1l_lag_object(m, R(Z_OBJ_RAM_INDEX));        /* (a lag NMI the ROM took in this slot's turn: after it) */
        if (++R(Z_OBJ_RAM_INDEX) == R(Z_SPRITES_PTR)) { return; }
    }
}

/* ---- the explosions (7:C32A, 7:F841) ------------------------------------------------ */

/* 7:F853 _create_explosion_object_common: slot X a piece of the explosion
 * ($0D its pointer, $0C the direction, counted down; $0E its flags). */
static int create_explosion_common(Mm1lMachine *m, uint8_t x)
{
    uint8_t y = R(0x0C);
    R(A_OBJ_POINTER + x) = R(0x0D);
    R(A_OBJ_X_SPEED_FRAC + x) = RD(0xF88Au + y);
    R(A_OBJ_X_SPEED + x) = RD(0xF896u + y);
    R(A_OBJ_Y_SPEED_FRAC + x) = RD(0xF8A2u + y);
    R(A_OBJ_Y_SPEED + x) = RD(0xF8AEu + y);
    R(A_OBJ_FLAG + x) = (uint8_t)(RD(0xF8BAu + y) | R(0x0E));
    R(A_OBJ_FRAMESET + x) = 0x10u;
    R(A_OBJ_FROZEN + x) = 0u;
    R(A_OBJ_TIMER + x) = 0u;
    --R(0x0C);
    return !(R(0x0C) & 0x80u);
}

/* 7:F841 _create_explosion_object: at slot Y's place.  Returns 1 while
 * $0C is not negative (BPL). */
int mm1l_create_explosion_object(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    R(A_OBJ_Y + x) = R(A_OBJ_Y + y);
    R(A_OBJ_X + x) = R(A_OBJ_X + y);
    R(A_OBJ_SCREEN + x) = R(A_OBJ_SCREEN + y);
    return create_explosion_common(m, x);
}

int mm1l_create_explosion_object_common(Mm1lMachine *m, uint8_t x)
{
    return create_explosion_common(m, x);
}

/* 7:C317 _explosion_timer: a frame of the world while an explosion runs. */
int mm1l_explosion_timer(Mm1lMachine *m)
{
    if (R(Z_OBJ_RAM_INDEX) == 0u) { mm1l_run_bosses_ai(m); }
    mm1l_run_objects(m);
    mm1l_sprites(m);
    mm1l_nmi_wait(m);
    return --R(Z_TIMER) != 0u;
}

/* 7:C32A _explosion: slot $59's burst -- pieces ($5A's pointer) every
 * fourth frame of 12 about it, then the twelve flying out. */
void mm1l_explosion(Mm1lMachine *m)
{
    R(Z_TIMER) = 0x0Cu;
    do {
        if ((R(Z_TIMER) & 3u) == 0u) {
            uint8_t x = 2u;
            R(Z_OBJ_RAM_INDEX) = R(Z_TILES_ADDRESS);
            if (!mm1l_check_object(m, &x)) {
                uint8_t y = (uint8_t)(R(Z_TIMER) >> 2);
                unsigned s;
                mm1l_generate_object_common(m, 0xF8u, x);
                R(A_OBJ_POINTER + x) = R(Z_OBJECT_POINTER);
                R(A_OBJ_FLAG + x) = 0x08u;
                R(A_OBJ_FRAMESET + x) = 0x10u;
                s = (unsigned)R(A_OBJ_X + x) + RD(0xC30Eu - 1u + y);
                R(A_OBJ_X + x) = (uint8_t)s;
                R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN + x) + RD(0xC311u - 1u + y) + (s >> 8));
                R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + RD(0xC314u - 1u + y));
                mm1l_object_speed_init(m, x, 8u);
            }
        }
    } while (mm1l_explosion_timer(m));
    R(0x0C) = 0x0Bu;
    R(0x0D) = R(Z_OBJECT_POINTER);
    R(0x0E) = 0u;
    for (;;) {
        uint8_t x = 2u;
        if (mm1l_check_object(m, &x)) { break; }
        if (!mm1l_create_explosion_object(m, x, R(Z_TILES_ADDRESS))) { break; }
    }
    mm1l_track_queue(m, 0x12u);                        /* track_explosion */
}
