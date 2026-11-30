/* lift_wide.h -- widescreen for the lifted games (MM1, MM3-MM6) that draw
 * through mm3_video (docs/WIDESCREEN_PLAN.md §3-§5).
 *
 * Each engine fills one LiftWide.  Its functions are PURE reads -- of the
 * ROM and of `ram`, a copy of the game's RAM -- so WIDE (standard spawn)
 * is display only, as MM2's is.
 *
 * Which RAM: when a host's frame callback runs, the picture it renders is
 * the one the last NMI latched (its scroll, its OAM DMA), made by the
 * game's PREVIOUS pass, while the game's RAM already holds this pass.  So a
 * host keeps the RAM as it was at the previous callback (LiftWideSrc.ram)
 * and the wings read that: they then show the same frame as the centre.
 */
#ifndef LIFT_WIDE_H
#define LIFT_WIDE_H

#include <stdlib.h>
#include <string.h>

#include "core/mm3_video.h"

typedef struct {
    const uint8_t *ram;               /* the game's 2 KB of RAM, as the picture's pass left it */
    const Mm3Rom  *rom;
    const void    *m;                 /* the machine (Mm3Machine, ...), for host-only fields */
} LiftWideSrc;

typedef struct {
    /* World X of the centre's first column (the camera), in pixels. */
    long     (*cam)(const LiftWideSrc *s);
    /* In a room, playing, scrolled as a room scrolls: the wings can be
     * drawn.  0: black wings (menus, scenes, room slides, boss doors). */
    int      (*ok)(const LiftWideSrc *s);
    /* The stage map at world column wx, nametable row (0-29): tile and
     * 2-bit palette; 0 past the current room's ends (black).  user: the
     * LiftWideSrc. */
    Mm3WideBg bg;
    /* The live objects' sprites, at their 16-bit screen X (pieces in the
     * centre are left to the game's own picture). */
    unsigned (*sprites)(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max);
    /* Standard spawn: the spawn-table entries in the wings the spawner has
     * not reached, as ghosts (alpha MM3_WIDE_GHOST_ALPHA).  NULL: none. */
    unsigned (*ghosts)(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max);
} LiftWide;

#define MM3_WIDE_GHOST_ALPHA 128u

/* An engine's sprites() marks the pieces it just emitted for one object:
 * slot = the enemy's slot when the enemy can leave the window for good
 * (despawn), else $FF. */
static inline void lift_wide_tag(Mm3WideSprite *out, unsigned from, unsigned to, unsigned slot)
{
    for (; from < to; ++from) { out[from].slot = (uint8_t)slot; }
}

/* Standard spawn (§4): an enemy the game despawns for leaving the 256
 * window -- mid-view now -- stays where it went as a ghost and fades out
 * instead of popping out of existence.  View bookkeeping only (as MM2's
 * sdl_wide_despawn_ghosts): each frame keeps every enemy slot's pieces; a
 * slot last seen at a window edge whose enemy is gone (or replaced, far
 * away) leaves that pose in the world, fading over LIFT_WIDE_FADE frames. */
#define LIFT_WIDE_FADE       30u
#define LIFT_WIDE_POSE_TILES 32u
typedef struct {
    long          cam;
    unsigned      n;
    Mm3WideSprite t[LIFT_WIDE_POSE_TILES];
} LiftWidePose;
typedef struct {
    int          valid;
    LiftWidePose last[32];            /* by slot, the previous frame's */
    LiftWidePose fading[16];
    unsigned     left[16];
} LiftWideFade;

static inline long lift_wide_pose_x(const LiftWidePose *p)
{
    long sum = 0L;
    unsigned k;
    for (k = 0u; k < p->n; ++k) { sum += p->t[k].x; }
    return p->n ? sum / (long)p->n + 4L : 0L;
}

static inline unsigned lift_wide_fade(LiftWideFade *f, int on, long cam, const Mm3WideSprite *spr, unsigned nspr,
                                      Mm3WideSprite *out, unsigned max)
{
    static LiftWidePose now[32];
    unsigned s, g, k, n = 0u;
    if (f == NULL) { return 0u; }
    if (!on) { memset(f, 0, sizeof *f); return 0u; }
    for (s = 0u; s < 32u; ++s) { now[s].n = 0u; now[s].cam = cam; }
    for (k = 0u; k < nspr; ++k) {
        LiftWidePose *p;
        if (spr[k].slot >= 32u || spr[k].alpha != 0u) { continue; }
        p = &now[spr[k].slot];
        if (p->n < LIFT_WIDE_POSE_TILES) { p->t[p->n++] = spr[k]; }
    }
    for (s = 0u; s < 32u && f->valid; ++s) {
        const LiftWidePose *was = &f->last[s];
        long x0, x1;
        if (was->n == 0u) { continue; }
        x0 = lift_wide_pose_x(was);
        if (x0 >= 24L && x0 <= 232L) { continue; }             /* not at a window edge */
        x1 = lift_wide_pose_x(&now[s]) + cam - was->cam;
        if (now[s].n != 0u && labs(x1 - x0) <= 32L) { continue; }   /* still there */
        for (g = 0u; g < 16u && f->left[g] != 0u; ++g) { }
        if (g < 16u) { f->fading[g] = *was; f->left[g] = LIFT_WIDE_FADE; }
    }
    memcpy(f->last, now, sizeof now);
    f->valid = 1;
    for (g = 0u; g < 16u; ++g) {
        if (f->left[g] == 0u) { continue; }
        for (k = 0u; k < f->fading[g].n && n < max; ++k) {
            out[n] = f->fading[g].t[k];
            out[n].x     = (int16_t)(f->fading[g].t[k].x + f->fading[g].cam - cam);   /* it stays put */
            out[n].slot  = 0xFFu;
            out[n].alpha = (uint8_t)(MM3_WIDE_GHOST_ALPHA * f->left[g] / LIFT_WIDE_FADE);
            ++n;
        }
        --f->left[g];
    }
    return n;
}

/* A PRG byte of 8 KB bank `bank` at CPU address addr (any of the four
 * windows: only addr's low 13 bits are used). */
static inline uint8_t lift_prg(const Mm3Rom *rom, unsigned bank, unsigned addr)
{
    unsigned banks = rom->prg_banks ? rom->prg_banks : 32u;      /* (MM3's bind leaves it 0: 32) */
    return rom->prg[((size_t)bank % banks) * 0x2000u + (addr & 0x1FFFu)];
}

/* The view for one frame (after the machine's render): the centre plus the
 * wings, or black wings when ok says no.  ghosts: draw the pending ones. */
static inline void lift_wide_view(const LiftWide *e, const LiftWideSrc *s, const uint8_t pal[32],
                                  const uint8_t *centre, int ghosts, LiftWideFade *fade, uint8_t *out)
{
    static Mm3WideSprite spr[768];
    unsigned n = 0u, k, nlive;
    int      ok;
    if (mm3_video_last_lines == NULL) { return; }      /* nothing rendered yet */
    ok = e != NULL && s->ram != NULL && e->ok(s);
    for (k = 0u; k < 768u; ++k) { spr[k].slot = 0xFFu; }
    if (ok && e->sprites != NULL) { n = e->sprites(s, spr, 512u); }
    nlive = n;
    if (ok && ghosts && e->ghosts != NULL) {
        k = n;
        n += e->ghosts(s, spr + n, 640u - n);
        lift_wide_tag(spr, k, n, 0xFFu);
    }
    n += lift_wide_fade(fade, ok && ghosts, ok ? e->cam(s) : 0L, spr, nlive, spr + n, 768u - n);
    mm3_video_wide(pal, s->rom, mm3_video_last_lines, ok ? e->cam(s) : 0L, ok ? e->bg : NULL, s,
                   spr, n, centre, out);
}

extern const LiftWide mm1l_wide;
extern const LiftWide mm3_wide;
extern const LiftWide mm4_wide;
extern const LiftWide mm5_wide;
extern const LiftWide mm6_wide;

#endif /* LIFT_WIDE_H */
