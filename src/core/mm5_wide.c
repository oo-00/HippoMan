/* mm5_wide.c -- Mega Man 5's widescreen wings (lift_wide.h,
 * docs/WIDESCREEN_PLAN.md §3).  Pure reads of the ROM and of the RAM copy
 * the picture's pass left (LiftWideSrc); nothing of the game's is written.
 *
 * The map, as mm5_column_queue reads it (mm5_stage.c): screen `scr`'s
 * layout id L at $A900+scr in the stage's bank ($26; screens >= $80 read
 * as 0); the layout (64 block ids, 8 x 8 32-px blocks, row-major) at
 * $B600+L*64, a 32-px block's four 16-px metatiles (TL TR BL BR) at
 * $B200+b*4, a metatile's four tiles at $AD00/$AE00/$AF00/$B000 and its
 * palette at $B100 -- those in the TILE bank ($D4C2[stage]; stage $0E by
 * screen, $D793).  A metatile as drawn ($D703): replaced by the $06BC
 * list's entry for (screen, block, quarter), or blank where $0680's
 * broken-block bits say (unless $59 or $1E).
 *
 * The rooms: $A950 by room ($29 & $1F): $2A the room's last screen index,
 * $2B the camera's screen within it, bits 6-7 of $29 a vertical room.
 */
#include "core/lift_wide.h"
#include "core/mm5_machine.h"

#define R(a) (s->ram[(a) & 0x7FFu])

/* WIDE SPAWN (mm5_machine.h): the engine's wing width, 0 off. */
static long wide_w(const LiftWideSrc *s)
{
    return s->m != NULL ? (long)((const Mm5Machine *)s->m)->wide_spawn : 0L;
}

static long cam(const LiftWideSrc *s)
{
    return (long)R(0xF9u) * 256L + R(0xFCu);
}

/* The current room's screens [first, last] (the camera's $F9 within it). */
static void room(const LiftWideSrc *s, unsigned *first, unsigned *last)
{
    *first = (uint8_t)(R(0xF9u) - R(0x2Bu));
    *last  = *first + R(0x2Au);
}

static int ok(const LiftWideSrc *s)
{
    if (R(0x80u) == 0u) { return 0; }                 /* no game thread: the front end */
    if (R(0x26u) >= 0x10u) { return 0; }              /* menus, castle maps, ending, password */
    if (R(0x59u) != 0u) { return 0; }                 /* the weapon menu */
    if (R(0xF0u) != 0u) { return 0; }                 /* rendering off */
    if (R(0x2Cu) != 1u || (R(0x29u) & 0xC0u) != 0u) { return 0; }   /* not a horizontal room */
    if (R(0x46u) != 0u) { return 0; }                 /* rooms offset by $FA/$FB (Dark's shaft, Gyro's rise, Wily's) */
    if (R(0x1Eu) != 0u || R(0x55u) != 0u) { return 0; }   /* an object's rows drawn (the whale, Gyro's climb, Wily's) */
    if (R(0xA5u) != 0u || R(0xA2u) != 0u) { return 0; }   /* the latched nametable / Y scroll */
    if (R(0x9Au) != 0u && R(0x9Au) != 4u) { return 0; }  /* IRQ splits but the Wave/Charge parallax */
    /* A room slide or a vertical scroll runs its own frames (mm5_camera.c,
     * transition_frame), which leave $3C-$3F behind Mega Man's position
     * (the game loop sets them each frame, $DF13).  And at a room's last
     * screen the camera is held at $FC = 0: else a slide (left, into the
     * room on the left's last screen). */
    if (R(0x3Cu) != R(0x0330u) || R(0x3Du) != R(0x0348u) || R(0x3Eu) != R(0x0378u)) { return 0; }
    if (R(0x2Bu) == R(0x2Au) && R(0xFCu) != 0u) { return 0; }
    /* A boss's shutter opening ($1ED0FC, from slide_right): the room on the
     * right is already in $29 ($2B = 0) and he is held at X $F0 while the
     * shutter's tiles are queued (not in the map). */
    if (R(0xFCu) == 0u && R(0x2Bu) == 0u && R(0x0330u) == 0xF0u && (R(0x29u) & 0x1Fu) != 0u &&
        (lift_prg(s->rom, R(0x26u), 0xA968u + (R(0x29u) & 0x1Fu)) & 0x80u)) { return 0; }
    {                                                 /* his states: out, the victory, a boss's bar, Wily's scenes */
        unsigned st = R(0x30u);
        if (st == 0x10u || st == 0x18u || st == 0x19u || (st >= 0x1Cu && st <= 0x23u)) { return 0; }
    }
    return 1;
}

/* A byte at CPU address a with the tile/stage bank at $A000. */
static uint8_t rdp(const LiftWideSrc *s, unsigned bank_a000, unsigned a)
{
    a &= 0xFFFFu;
    if (a < 0xC000u) { return lift_prg(s->rom, bank_a000, a); }
    return lift_prg(s->rom, a < 0xE000u ? 0x1Eu : 0x1Fu, a);
}

/* Gyro Man's crumbling block (type $0C, mm5_player.c crumble): marked in
 * $0680 as it is made, drawn gone only after its $2A frames ($0468). */
static int crumbling(const LiftWideSrc *s, unsigned scr, unsigned b, unsigned q)
{
    unsigned x;
    for (x = 8u; x < 0x18u; ++x) {
        if (R(0x0300u + x) == 0x0Cu && R(0x0468u + x) != 0u && R(0x0480u + x) == b &&
            R(0x0498u + x) == q && R(0x0348u + x) == scr) { return 1; }
    }
    return 0;
}

/* Dark Man 4's room put back (mm5_player.c, the table at $1B:$8F7F: screen,
 * block, quarter, metatile, Y, X): each piece drawn at its Y/X and listed
 * at $06BC -- one ($03 $01 $80 $34) with a quarter that no place matches,
 * so the list never redraws it, but drawn at its Y/X all the same. */
static int dm4_piece(const LiftWideSrc *s, unsigned k, unsigned b, unsigned q)
{
    unsigned i, j, yy, xx;
    for (i = 0u; i < 12u; ++i) {
        for (j = 0u; j < 4u; ++j) {
            if (lift_prg(s->rom, 0x1Bu, 0x8F7Fu + i * 6u + j) != R(0x06BCu + k + j)) { break; }
        }
        if (j < 4u) { continue; }
        yy = lift_prg(s->rom, 0x1Bu, 0x8F7Fu + i * 6u + 4u);
        xx = lift_prg(s->rom, 0x1Bu, 0x8F7Fu + i * 6u + 5u);
        return b == (((yy >> 2) & 0x38u) | (xx >> 5)) && q == ((((yy >> 2) >> 1) & 2u) | ((xx >> 4) & 1u));
    }
    return 0;
}

/* The boss's shutter shut behind him ($1ED16B, mm5_shutter_close): three
 * metatiles marked in $0680 (block $D2B3, quarter $D2B4, on down), of which
 * only one 8-px column ($D2B1/$D2B2's) was drawn: metatile $D2B5's right
 * column, the quarters' palette its; the other column is the map's.  (Once
 * the column is drawn again it is metatile 0, as any broken block.)
 * -1: not the shutter's; 1: *tile and *pal; 0: *pal, the map's tile. */
static int shutter(const LiftWideSrc *s, unsigned st, unsigned b, unsigned q, unsigned col, unsigned row,
                   unsigned tb, uint8_t *tile, uint8_t *pal)
{
    unsigned x, sb, sq, k, mt;
    x  = (st == 0x0Eu) ? lift_prg(s->rom, 0x1Eu, 0xD793u + R(0xF9u)) : st;
    x  = (x * 5u) & 0xFFu;
    sb = lift_prg(s->rom, 0x1Eu, 0xD2B3u + x);
    sq = lift_prg(s->rom, 0x1Eu, 0xD2B4u + x);
    for (k = 0u; k < 3u; ++k) {
        if (k != 0u) {
            sq ^= 2u;
            if (!(sq & 2u)) { sb += 8u; }
        }
        if (sb == b && sq == q) { break; }
    }
    if (k == 3u) { return -1; }
    mt   = lift_prg(s->rom, 0x1Eu, 0xD2B5u + x);
    *pal = (uint8_t)(rdp(s, tb, 0xB100u + mt) & 3u);
    if (col == (lift_prg(s->rom, 0x1Eu, 0xD2B2u + x) & 31u)) {
        *tile = rdp(s, tb, ((row & 1u) ? 0xB000u : 0xAE00u) + mt);
        return 1;
    }
    return 0;                                          /* the map's tile, in its palette */
}

/* A $0780-style queue entry (address hi, lo, count - 1, bytes) applied to
 * nametable 0's (row, col): its tile, or (an attribute entry) the palette
 * of that place's quarter. */
static void queue_put(unsigned addr, unsigned n, const uint8_t *v, unsigned row, unsigned col,
                      uint8_t *tile, uint8_t *pal)
{
    unsigned i;
    for (i = 0u; i < n; ++i, ++addr) {
        unsigned a = addr & 0x3FFu;
        if (a >= 0x3C0u) {
            if (a - 0x3C0u == (row >> 2) * 8u + (col >> 2)) {
                *pal = (uint8_t)((v[i] >> (((row & 2u) ? 4u : 0u) | ((col & 2u) ? 2u : 0u))) & 3u);
            }
        } else if (a == row * 32u + col) {
            *tile = v[i];
        }
    }
}

/* Wily 3's teleporter room ($26 $0E, screen 3), drawn as it is come into
 * (bank $0B $8000, mm5_game.c teleporter_room): each master beaten ($6B)
 * his teleporter covered ($80AB's 4 x 4 tiles and attribute pair at $80CD's
 * place), and all eight: the way on ($80E5's queue). */
static void teleporters(const LiftWideSrc *s, unsigned row, unsigned col, uint8_t *tile, uint8_t *pal)
{
    const Mm3Rom *rom = s->rom;
    uint8_t  v[8];
    unsigned k, y, r, i, p, n, addr;
    for (k = 0u; k < 8u; ++k) {
        if (!(R(0x6Bu) & (1u << k))) { continue; }
        y    = 0x15u - 3u * k;
        addr = ((unsigned)lift_prg(rom, 0x0Bu, 0x80CDu + y) << 8) | lift_prg(rom, 0x0Bu, 0x80CEu + y);
        for (r = 0u; r < 4u; ++r) {
            for (i = 0u; i < 4u; ++i) { v[i] = lift_prg(rom, 0x0Bu, 0x80ABu + r * 7u + 3u + i); }
            queue_put(addr + r * 0x20u, 4u, v, row, col, tile, pal);
        }
        v[0] = lift_prg(rom, 0x0Bu, 0x80ABu + 0x1Fu);
        v[1] = lift_prg(rom, 0x0Bu, 0x80ABu + 0x20u);
        queue_put(0x2300u | lift_prg(rom, 0x0Bu, 0x80ABu + 0x1Du) | lift_prg(rom, 0x0Bu, 0x80CFu + y), 2u, v,
                  row, col, tile, pal);
    }
    if (R(0x6Bu) != 0xFFu) { return; }
    for (p = 0x80E5u; lift_prg(rom, 0x0Bu, p) < 0x80u; p += n + 3u) {
        addr = ((unsigned)lift_prg(rom, 0x0Bu, p) << 8) | lift_prg(rom, 0x0Bu, p + 1u);
        n    = lift_prg(rom, 0x0Bu, p + 2u) + 1u;
        for (i = 0u; i < n && i < 8u; ++i) { v[i] = lift_prg(rom, 0x0Bu, p + 3u + i); }
        queue_put(addr, n, v, row, col, tile, pal);
    }
}

static int bg(const void *user, long wx, unsigned row, uint8_t *tile, uint8_t *pal)
{
    static const unsigned tiles[4] = { 0xAD00u, 0xAE00u, 0xAF00u, 0xB000u };
    const LiftWideSrc *s = (const LiftWideSrc *)user;
    unsigned st = R(0x26u), first, last, scr, y, L, tb, ptr, col, b, q, blk, t, k;
    if (wx < 0L || row > 29u || st >= 0x10u) { return 0; }
    room(s, &first, &last);
    scr = (unsigned)(wx >> 8);
    if (scr < first || scr > last || scr > 0xFFu) { return 0; }
    y   = scr < 0x80u ? scr : 0u;
    L   = rdp(s, st, 0xA900u + y);
    tb  = (st == 0x0Eu) ? lift_prg(s->rom, 0x1Eu, 0xD793u + y) : lift_prg(s->rom, 0x1Eu, 0xD4C2u + st);
    ptr = (0xB600u + L * 64u) & 0xFFFFu;
    col = (unsigned)(wx >> 3) & 31u;
    b   = (row >> 2) * 8u + (col >> 2);
    q   = ((row >> 1) & 1u) * 2u + ((col >> 1) & 1u);
    blk = rdp(s, tb, ptr + b);
    t   = rdp(s, tb, 0xB200u + blk * 4u + q);
    if (R(0x59u) == 0u) {                             /* tile_as_drawn ($D703) */
        for (k = R(0x43u); k != 0u; k = (k - 4u) & 0xFFu) {
            if (R(0x06BCu + k) == y && R(0x06BDu + k) == b && R(0x06BEu + k) == q) {
                t = R(0x06BFu + k);
                goto out;
            }
            if (st == 0x0Bu && R(0x06BCu + k) == y && (R(0x06BEu + k) & 0x80u) && dm4_piece(s, k, b, q)) {
                t = R(0x06BFu + k);
                goto out;
            }
        }
        /* $0680 holds two screens' broken blocks, by parity: only the two
         * the centre shows ($F9, $F9 + 1) are taken from it -- screen
         * $F9 - 1 (a left wing) would read $F9 + 1's.  Its last byte
         * ($06BF) is the teleporter room's list's too ($812C's $FF, written
         * after the room was drawn): not a mark there. */
        if (R(0x1Eu) == 0u && (scr == R(0xF9u) || scr == (unsigned)R(0xF9u) + 1u)) {
            unsigned r = (b >> 1) | lift_prg(s->rom, 0x1Fu, 0xF2C2u + (y & 1u));
            if (!(st == 0x0Eu && scr == 3u && r == 0x3Fu) && R(0x0680u + (r & 0x3Fu)) & lift_prg(s->rom, 0x1Fu, 0xF2B2u + (((b & 1u) << 2) | q))) {
                int sh = (scr == first) ? shutter(s, st, b, q, col, row, tb, tile, pal) : -1;
                if (sh == 1) { return 1; }
                if (sh == 0) {
                    *tile = rdp(s, tb, tiles[(row & 1u) * 2u + (col & 1u)] + t);
                    return 1;
                }
                if (!crumbling(s, scr, b, q)) { t = 0u; }
            }
        }
    }
out:
    *tile = rdp(s, tb, tiles[(row & 1u) * 2u + (col & 1u)] + t);
    *pal  = (uint8_t)(rdp(s, tb, 0xB100u + t) & 3u);
    if (st == 0x0Eu && scr == 3u) { teleporters(s, row, col, tile, pal); }
    return 1;
}

/* ---- the sprites (mm5_objects.c draw_slot / draw_anim / draw_frame) ------- */

typedef struct {
    const LiftWideSrc *s;
    unsigned f5, f6;                  /* the banks at $8000 / $A000 */
} Banks;

static uint8_t rds(const Banks *k, unsigned a)
{
    a &= 0xFFFFu;
    if (a < 0xA000u) { return lift_prg(k->s->rom, k->f5, a); }
    if (a < 0xC000u) { return lift_prg(k->s->rom, k->f6, a); }
    return lift_prg(k->s->rom, a < 0xE000u ? 0x1Eu : 0x1Fu, a);
}

static void banks_for(Banks *k, uint8_t type)
{
    unsigned a = lift_prg(k->s->rom, 0x1Fu, 0xE33Bu + type);
    if (a != k->f5) { k->f5 = a; k->f6 = a + 1u; }
}

/* Frame `frame` ($8000/$8200, or $8100/$8300 when half) at screen X sx
 * (16-bit), Y ylo, flags as $0528: its pieces into out.  0 pieces when its
 * CHR bank is not the one the picture holds. */
static unsigned emit_frame(const Banks *k, uint8_t frame, int half, long sx, uint8_t ylo, uint8_t flags,
                           uint8_t alpha, Mm3WideSprite *out, unsigned max)
{
    const LiftWideSrc *s = k->s;
    unsigned p, off, bank, cnt, i, n = 0u;
    uint8_t  a = (uint8_t)((flags & 0x70u) << 1), flip = (uint8_t)(a & 0xC0u), prio = (uint8_t)(a & 0x20u);
    p = half ? (rds(k, 0x8100u + frame) | ((unsigned)rds(k, 0x8300u + frame) << 8))
             : (rds(k, 0x8000u + frame) | ((unsigned)rds(k, 0x8200u + frame) << 8));
    bank = (rds(k, p + 3u) >> 6) & 3u;
    if (bank != 1u && R(0xECu + bank) != rds(k, p)) { return 0u; }
    cnt = rds(k, p + 1u);
    i   = rds(k, p + 2u);
    off = rds(k, 0x8400u + i) | ((unsigned)rds(k, 0x8500u + i) << 8);
    for (i = 0u; i <= cnt && n < max; ++i) {
        uint8_t  dy = rds(k, off + 2u * i), dx = rds(k, off + 2u * i + 1u);
        unsigned ys;
        long     px;
        if (flip & 0x80u) { dy = (uint8_t)(0xF8u - dy); }
        ys = (unsigned)ylo + dy;
        if ((dy & 0x80u) ? (ys <= 0xFFu) : (ys > 0xFFu)) { continue; }
        if (flip & 0x40u) { dx = (uint8_t)(0xF8u - dx); }
        px = sx + (long)(int8_t)dx;
        if (px < -8L - 72L || px >= 256L + 72L) { continue; }
        out[n].x     = (int16_t)px;
        out[n].y     = (uint8_t)ys;
        out[n].tile  = rds(k, p + 3u + 2u * i);
        out[n].attr  = (uint8_t)((rds(k, p + 4u + 2u * i) ^ flip) | prio);
        out[n].alpha = alpha;
        ++n;
    }
    return n;
}

static unsigned slot_sprites(Banks *k, unsigned x, long c, Mm3WideSprite *out, unsigned max)
{
    const LiftWideSrc *s = k->s;
    uint8_t  type = R(0x0300u + x), flags = R(0x0528u + x), anim = R(0x0558u + x), fl, a;
    long     sx = (long)R(0x0348u + x) * 256L + R(0x0330u + x) - c;
    unsigned p, frame;
    long     w = wide_w(s);
    int      on = sx >= -w && sx < 256L + w;         /* (WIDE SPAWN: the wings' objects live) */
    if (!on) {                                        /* kept off the screen ($0528 bit 3, within $30) */
        long d = sx < 0L ? -sx : sx - 256L;
        if (!(flags & 0x08u) || d >= 0x30L) { return 0u; }
    }
    if (R(0x0390u + x) != 0u) { return 0u; }         /* above or below: not drawn */
    banks_for(k, type);
    if (flags & 0x04u) { return 0u; }
    if (anim == 0u) { return 0u; }
    p  = rds(k, 0x8600u + anim) | ((unsigned)rds(k, 0x8700u + anim) << 8);
    fl = (uint8_t)(R(0x05B8u + x) & 0x7Fu);
    a  = fl ? (uint8_t)(fl + 1u) : 0u;               /* the flash as it was drawn (decremented after) */
    if (a != 0u && !(type == 0x44u || type == 0x4Fu || type == 0x7Cu || type == 0xA0u || type == 0xA5u ||
                     type == 0xAAu)) {
        if (x == R(0x56u) && (R(0x2Fu) & 0x80u)) {
            if ((a >> 1) & 1u) { return emit_frame(k, 0x54u, 0, sx, R(0x0378u + x), flags, 0u, out, max); }
        } else if ((a >> 1) & 1u) {
            return 0u;
        }
    }
    frame = rds(k, p + 2u + (R(0x0540u + x) & 0x7Fu));
    if (frame == 0u) { return 0u; }
    return emit_frame(k, (uint8_t)frame, (rds(k, p) & 0x80u) != 0u, sx, R(0x0378u + x), flags, 0u, out, max);
}

static unsigned sprites(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    Banks    k;
    long     c = cam(s);
    unsigned n = 0u, i;
    k.s  = s;
    k.f5 = 0x1Bu;                                     /* the game loop's, as it draws ($DF0x) */
    k.f6 = R(0x26u);
    if (!(R(0x9Du) & 1u)) {                           /* the pass's order ($9D after its increment) */
        for (i = 0u; i < 0x18u; ++i) {
            if (R(0x0300u + i) != 0u) { unsigned n0 = n; n += slot_sprites(&k, i, c, out + n, max - n); lift_wide_tag(out, n0, n, i >= 8u ? i : 0xFFu); }
        }
    } else {
        for (i = 0x18u; i-- > 0u; ) {
            if (R(0x0300u + i) != 0u) { unsigned n0 = n; n += slot_sprites(&k, i, c, out + n, max - n); lift_wide_tag(out, n0, n, i >= 8u ? i : 0xFFu); }
        }
    }
    return n;
}

/* ---- the ghosts: the spawn list's entries the spawner has not reached ------ */

static unsigned ghosts(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    long     c = cam(s), px = (long)R(0x0348u) * 256L + R(0x0330u);
    unsigned st = R(0x26u), first, last, n = 0u, e, x;
    Banks    k;
    if (st >= 0x10u || wide_w(s) != 0L) { return 0u; }   /* (WIDE SPAWN: the wings' are out) */
    room(s, &first, &last);
    k.s  = s;
    k.f5 = 0u;
    k.f6 = 0u;
    for (e = 0u; e < 0x80u && n < max; ++e) {
        uint8_t  xhi = lift_prg(s->rom, st, 0xAA00u + e), id, d, type, anim, flags;
        long     wx, sx;
        unsigned p, frame;
        if (xhi == 0xFFu) { break; }                  /* the list's end */
        wx = (long)xhi * 256L + lift_prg(s->rom, st, 0xAA80u + e);
        sx = wx - c;
        if (e >= R(0xADu)) {
            if (!(sx > 255L && sx <= 255L + 72L + 16L)) { continue; }
        } else if (e < R(0xAEu)) {
            if (!(sx < 0L && sx >= -72L - 16L)) { continue; }
        } else {
            continue;
        }
        if ((unsigned)xhi < first || (unsigned)xhi > last) { continue; }   /* another room's */
        id = lift_prg(s->rom, st, 0xAB80u + e);
        if (id >= 0xC0u) { continue; }               /* an effect */
        if (R(0x0100u + (e >> 3)) & lift_prg(s->rom, 0x1Fu, 0xF2B2u + (e & 7u))) { continue; }   /* taken for good */
        for (x = 8u; x < 0x18u; ++x) {
            if (R(0x0300u + x) != 0u && R(0x0438u + x) == e) { break; }
        }
        if (x < 0x18u) { continue; }                  /* out already */
        d     = lift_prg(s->rom, 0x1Bu, 0x9A42u + id);
        type  = lift_prg(s->rom, 0x1Bu, 0x9AD2u + id);
        anim  = lift_prg(s->rom, 0x1Bu, 0x9BF2u + id);
        flags = (uint8_t)(d & 0x7Fu);
        if (!(d & 0x80u)) {                           /* facing Mega Man (dir 1: right) */
            flags = (uint8_t)((flags & 0xDFu) | (wx < px ? 0x20u : 0u));
        }
        if ((flags & 0x04u) || anim == 0u) { continue; }
        banks_for(&k, type);
        p = rds(&k, 0x8600u + anim) | ((unsigned)rds(&k, 0x8700u + anim) << 8);
        frame = 0u;                                   /* its first pass: the timer 0 against the ticks */
        if (rds(&k, p + 1u) == 0u && (rds(&k, p) & 0x7Fu) != 0u) { frame = 1u; }
        frame = rds(&k, p + 2u + frame);
        if (frame == 0u) { continue; }
        n += emit_frame(&k, (uint8_t)frame, (rds(&k, p) & 0x80u) != 0u, sx,
                        lift_prg(s->rom, st, 0xAB00u + e), flags, MM3_WIDE_GHOST_ALPHA, out + n, max - n);
    }
    return n;
}

const LiftWide mm5_wide = { cam, ok, bg, sprites, ghosts };
