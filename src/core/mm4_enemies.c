/* mm4_enemies.c -- Mega Man 4's spawner (bank $38 $8000) and the object
 * routines every stage shares, transcribed.  See mm4_enemies.h. */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"
#include "core/mm4_weapons.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_XSUB    0x0318u
#define O_X       0x0330u
#define O_XHI     0x0348u
#define O_YSUB    0x0360u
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
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u
#define O_FLASH   0x05B8u

/* $3EDC00 */
void mm4_slot_gone(Mm4Machine *m, uint8_t x)
{
    R(O_RHI + x) = 0u;
    R(O_TYPE + x) = 0u;
    R(O_FLASH + x) = 0u;
    R(O_HP + x) = 0u;
    R(O_SPAWN + x) = 0xFFu;
}

/* ---- the spawner (bank $38) ---------------------------------------------------------- */

/* $388080: spawn-list entry Y ($04): a palette change ($C0 up: sprite
 * palette $84ED's colours $854E.., or the palette animation $851D armed),
 * or an object into a free slot (23 down to 8) unless it is out already
 * ($0438) or taken for good ($0100 bits). */
static void spawn_entry(Mm4Machine *m, uint8_t y)
{
    uint8_t id, x;
    R(0x04) = y;
    id = RD(0xB280u + y);
    if (id >= 0xC0u) {
        uint8_t a;
        y = (uint8_t)(id & 0x3Fu);
        x = RD(0x84EDu + y);
        a = RD(0x851Du + y);
        if (a & 0x80u) {
            if (a == R(0x06F0u + x)) { return; }
            R(0x06F0u + x) = a;
            R(0x06F4u + x) = 0u;
            R(0x06F8u + x) = 0u;
            return;
        }
        y = (uint8_t)(a << 2);
        R(0x06F0u + x) = 0u;
        R(0x18) = 0u;
        x = (uint8_t)(x << 2);
        if (x == 0u) {
            R(0x0600) = RD(0x854Du + y);
            R(0x0620) = RD(0x854Du + y);
        }
        R(0x05) = 3u;
        do {
            R(0x0601u + x) = RD(0x854Eu + y);
            R(0x0621u + x) = RD(0x854Eu + y);
            ++y;
            ++x;
        } while (--R(0x05) != 0u);
        if (R(0x0135) != 0u) { return; }
        R(0x18) = 0xFFu;
        return;
    }
    for (x = 0x17u; x != 7u; --x) {
        if (R(O_SPAWN + x) == R(0x04)) { return; }
    }
    if (mm4_free_slot_x(m, &x)) { return; }
    R(0x05) = RD(0xFCBFu + (R(0x04) & 7u));
    if (R(0x0100u + (R(0x04) >> 3)) & R(0x05)) { return; }
    y = R(0x04);
    R(O_SPAWN + x) = y;
    R(O_XHI + x) = RD(0xB100u + y);
    R(O_X + x) = RD(0xB180u + y);
    R(O_Y + x) = RD(0xB200u + y);
    y = RD(0xB280u + y);
    R(O_FLAGS + x) = RD(0x817Fu + y);
    R(O_TYPE + x) = RD(0x820Fu + y);
    R(O_BOX + x) = RD(0x829Fu + y);
    mm4_anim_set(m, x, RD(0x832Fu + y));
    mm4_face_player(m, x);
    R(O_HP + x) = RD(0x83BFu + y);
    y = RD(0x844Fu + y);
    R(O_VXSUB + x) = RD(0x84DFu + y);
    R(O_VX + x) = RD(0x84E6u + y);
    mm4_fall_speed(m, x);
    R(O_YHI + x) = 0u;
    R(O_XSUB + x) = 0u;
    R(O_YSUB + x) = 0u;
    R(O_RLO + x) = 0u;
    R(O_RHI + x) = 0u;
    R(0x0468u + x) = 0u;
    R(0x0480u + x) = 0u;
    R(0x0498u + x) = 0u;
    R(0x04B0u + x) = 0u;
    R(0x04C8u + x) = 0u;
    R(0x04E0u + x) = 0u;
    R(0x04F8u + x) = 0u;
    R(0x0510u + x) = 0u;
}

/* $388000: the list against the camera's edges ($00/$01 its left, $02/$03
 * its right, $FC + $FF): moving right ($2F bit 0), entries passing the
 * right edge are spawned ($9E on) and the left index follows; moving left,
 * those passing the left edge ($9F back) and the right index follows. */
void mm4_spawner(Mm4Machine *m)
{
    unsigned s;
    uint8_t y;
    R(0x00) = R(0xFC);
    s = (unsigned)R(0xFC) + 0xFFu;
    R(0x02) = (uint8_t)s;
    R(0x01) = R(0xF9);
    R(0x03) = (uint8_t)(R(0xF9) + (s >> 8));
    if (m->wide_spawn != 0u) {                         /* WIDE SPAWN: the edges wl / wr further out */
        long wl, wr, cam = (long)R(0xF9) * 256L + R(0xFC), l, r;
        mm4_wide_edges(m, &wl, &wr);
        l = cam - wl;
        r = cam + 255L + wr;
        if (l < 0L) { l = 0L; }
        if (r > 0xFFFFL) { r = 0xFFFFL; }
        R(0x00) = (uint8_t)l;
        R(0x01) = (uint8_t)(l >> 8);
        R(0x02) = (uint8_t)r;
        R(0x03) = (uint8_t)(r >> 8);
    }
    if (!(R(0x2F) & 1u)) {
        for (;;) {                                     /* $8017 */
            y = R(0x9F);
            if (y == 0u) { break; }
            if (RD(0xB0FFu + y) < R(0x01)) { break; }
            if (RD(0xB0FFu + y) == R(0x01) && RD(0xB17Fu + y) < R(0x00)) { break; }
            spawn_entry(m, (uint8_t)(y - 1u));
            if (--R(0x9F) == 0u) { break; }
        }
        y = R(0x9E);                                   /* $8033 */
        if (y != 0u) {
            do {
                if (RD(0xB0FFu + y) < R(0x03)) { break; }
                if (RD(0xB0FFu + y) == R(0x03) && RD(0xB17Fu + y) < R(0x02)) { break; }
            } while (--y != 0u);
        }
        R(0x9E) = y;
        return;
    }
    for (;;) {                                         /* $804F */
        y = R(0x9E);
        if (R(0x03) < RD(0xB100u + y)) { break; }
        if (R(0x03) == RD(0xB100u + y) && R(0x02) < RD(0xB180u + y)) { break; }
        spawn_entry(m, y);
        if (++R(0x9E) == 0u) { break; }
    }
    y = R(0x9F);                                       /* $8068 */
    for (;;) {
        if (R(0x01) < RD(0xB100u + y)) { break; }
        if (R(0x01) == RD(0xB100u + y) && R(0x00) < RD(0xB180u + y)) { break; }
        if (++y == 0u) { break; }
    }
    R(0x9F) = y;
}

/* ---- the routines every stage shares -------------------------------------------------- */

/* $3FFC14: $00 / $01: the quotient in $02, the remainder in $03. */
void mm4_divide8(Mm4Machine *m)
{
    uint8_t y;
    R(0x02) = 0u;
    R(0x03) = 0u;
    if ((R(0x00) | R(0x01)) == 0u) { return; }
    for (y = 8u; y != 0u; --y) {
        unsigned t;
        R(0x02) = (uint8_t)(R(0x02) << 1);
        t = (unsigned)R(0x00) << 1;
        R(0x00) = (uint8_t)t;
        R(0x03) = (uint8_t)((R(0x03) << 1) | (t >> 8));
        if (R(0x03) >= R(0x01)) {
            R(0x03) = (uint8_t)(R(0x03) - R(0x01));
            ++R(0x02);
        }
    }
}

/* $3FFC9E: slot x's spawn-list entry taken for good ($0100 bits). */
static void taken_for_good(Mm4Machine *m, uint8_t x)
{
    uint8_t e = R(O_SPAWN + x);
    R(0x00) = RD(0xFCBFu + (e & 7u));
    R(0x01) = (uint8_t)(R(0x00) ^ 0xFFu);
    R(0x0100u + (e >> 3)) = (uint8_t)((R(0x0100u + (e >> 3)) & R(0x01)) | R(0x00));
}

/* $3BBC11 / $3BBC15: energy (index 0) or the weapon's (index $A0; none for
 * the buster) filled $BC87,anim units, one every 4 frames with the game
 * held ($6B: its count), in frames of its own ($FCE3, three more
 * $FF1C). */
static void item_fill(Mm4Machine *m, uint8_t i, uint8_t anim)
{
    R(0x6B) = RD(0xBC87u + anim);
    while (R(0x00B0u + i) != 0x9Cu) {
        ++R(0x00B0u + i);
        mm4_frame_sprites(m, 1);
        mm4_sfx_x(m, 0x29u, (R(0x95) & 1u) ? 0xFFu : 0x18u);   /* X as $DB3A leaves it */
        mm4_thread_timer(m, 3u);
        if (--R(0x6B) == 0u) { break; }
    }
    R(0x6B) = 0u;
}

/* $3BBBDE: an item taken (slot x gone): by its animation ($BC8C/$BC92):
 * energy, weapon energy, a 1-up, an E-tank. */
static void item_take(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    uint16_t h;
    mm4_slot_gone(m, x);
    y = R(O_ANIM + x);
    R(0x00) = RD(0xBC8Cu + y);
    R(0x01) = RD(0xBC92u + y);
    h = (uint16_t)(R(0x00) | (R(0x01) << 8));
    switch (h) {
    case 0xBBF1u:                                      /* a 1-up */
        mm4_sfx_x(m, 0x1Fu, x);
        if (R(0xA1) != 9u) { ++R(0xA1); }
        break;
    case 0xBC01u:                                      /* an E-tank */
        mm4_sfx_x(m, 0x1Fu, x);
        if (R(0xA2) != 9u) { ++R(0xA2); }
        break;
    case 0xBC11u:
        item_fill(m, 0u, y);
        x = R(0xEB);
        break;
    case 0xBC15u:
        if (R(0xA0) != 0u) { item_fill(m, R(0xA0), y); }
        R(0x6B) = 0u;
        x = R(0xEB);
        break;
    case 0xBC41u:
        break;
    default:
        mm4_fault(m, 0x3B0000u | h);
        return;
    }
    mm4_slot_gone(m, x);                               /* $BC41 */
}

/* $3BBB6C (type $9D): the explosion; at its frame 4 (unless a boss is on)
 * the drop rolled -- 0-49 from the random number ($E6/$E7 stirred, the
 * divide $FC14) against $BC8D: an item (animation $BC92, box, probe set
 * $BC9C, 255 frames), or nothing. */
static void explosion(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    int y;
    if (R(O_FRAME + x) != 4u) { return; }
    if (R(0x0132) & 0x80u) { mm4_slot_gone(m, x); return; }
    s = (unsigned)R(0xE6) + R(0xE7) + 1u;              /* the CMP #$04's carry */
    s = (s & 0xFFu) - R(0x95) - (s > 0xFFu ? 0u : 1u);
    R(0xE6) = (uint8_t)s;
    s = (s & 0xFFu) - R(0xE5) - ((s >> 8) & 1u);
    s = (s & 0xFFu) + R(0x92) + (((s >> 8) & 1u) ? 0u : 1u);
    R(0xE7) = (uint8_t)s;
    R(0x00) = (uint8_t)s;
    R(0x01) = 0x32u;
    mm4_divide8(m);
    for (y = 4; y >= 0; --y) {
        if (R(0x03) < RD(0xBC8Du + (unsigned)y)) { break; }
    }
    if (y < 0) { mm4_slot_gone(m, x); return; }
    mm4_anim_set(m, x, RD(0xBC92u + (unsigned)y));
    R(O_BOX + x) = RD(0xBC97u + (unsigned)y);
    R(O_V0 + x) = RD(0xBC9Cu + (unsigned)y);
    R(O_V1 + x) = 0xFFu;
    mm4_fall_speed(m, x);
    R(O_RLO + x) = 0xC3u;
    R(O_RHI + x) = 0xBBu;
}

/* $3BBBC3: a dropped item: it falls (probe set $0468), taken when Mega
 * Man touches it; flashing from 60 frames left, gone at 0. */
static void item_drop(Mm4Machine *m, uint8_t x)
{
    (void)mm4_move_vertical(m, x, R(O_V0 + x));
    if (!mm4_player_touch(m, x)) { item_take(m, x); return; }
    if (R(O_V1 + x) < 0x3Cu) { R(O_FLASH + x) = R(O_V1 + x); }
    if (--R(O_V1 + x) == 0u) { mm4_slot_gone(m, x); }
}

/* $3BBC4A (type $C1): an item placed in the stage: taken for good when
 * touched ($FC9E; not type $C2), then as a dropped one -- or, animation
 * $51 up, one of the adaptors. */
void mm4_item_placed(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (mm4_player_touch(m, x)) { return; }
    if (R(O_TYPE + x) != 0xC2u) { taken_for_good(m, x); }
    mm4_slot_gone(m, x);
    y = R(O_ANIM + x);
    if (y < 0x51u) { item_take(m, x); return; }
    R(0x0064u + y) = 0x9Cu;
    mm4_music(m, 0x3Au);
    R(0x0148) = 0xFFu;
    R(0x30) = 0x11u;
}

int mm4_routine_common(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    (void)c;
    switch (key) {
    case 0x3A88C9u:                                    /* type 3: a shot bounced off, flying away */
        if (R(O_ANIM + x) == 0x4Au) {
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 0u;
        }
        mm4_move_dir_x_free(m, x);
        mm4_move_dir_y_free(m, x);
        return 1;
    case 0x3BBB6Cu: explosion(m, x); return 1;
    case 0x3BBBC3u: item_drop(m, x); return 1;
    case 0x3BBC4Au: mm4_item_placed(m, x); return 1;
    case 0x3BBC44u:                                    /* type $C2: not in state 4 */
        if (R(0x30) != 4u) { mm4_item_placed(m, x); }
        return 1;
    case 0x3BBC7Au:                                    /* a placed item that falls */
        if (mm4_move_vertical(m, x, 0x18u)) {
            R(O_RLO + x) = 0x4Au;
            R(O_RHI + x) = 0xBCu;
        }
        mm4_item_placed(m, x);
        return 1;
    default: return 0;
    }
}

void mm4_routine(Mm4Machine *m, uint8_t x, uint16_t addr, int c)
{
    uint32_t key = ((uint32_t)(addr >= 0xA000u ? R(0xF6) : 0x3Au) << 16) | addr;
    if (mm4_routine_common(m, x, key, c)) { return; }
    if (mm4_routine_bright(m, x, key, c)) { return; }
    if (mm4_routine_boss(m, x, key, c)) { return; }
    if (mm4_routine_toad(m, x, key, c)) { return; }
    if (mm4_routine_drill(m, x, key, c)) { return; }
    if (mm4_routine_pharaoh(m, x, key, c)) { return; }
    if (mm4_routine_ring(m, x, key, c)) { return; }
    if (mm4_routine_dust(m, x, key, c)) { return; }
    if (mm4_routine_dive(m, x, key, c)) { return; }
    if (mm4_routine_skull(m, x, key, c)) { return; }
    if (mm4_routine_cossack1(m, x, key, c)) { return; }
    if (mm4_routine_cossack2(m, x, key, c)) { return; }
    if (mm4_routine_wily1(m, x, key, c)) { return; }
    if (mm4_routine_wily2(m, x, key, c)) { return; }
    if (mm4_routine_weapons(m, x, key, c)) { return; }
    mm4_fault(m, key);
}
