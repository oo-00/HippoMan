/*
 * hippoman_overlay.h — cosmetic sprite overlay that masks a graphic over
 * Mega Man's head in the SDL frontend.
 *
 * Host-side only: the head images (25x25 PNGs in hippoman_images/, embedded as
 * RGBA via tools/hippoman_profiles.py -> hippoman_overlay_images.h) are drawn as
 * their own GPU textures in the present step, so they never touch the
 * ROM-faithful game/CHR pipeline and can be toggled on/off freely.
 *
 * Fidelity: the renderer runs with a logical size of the native NES resolution,
 * so SDL_RenderCopyEx samples the full-resolution source once, straight to the
 * final window pixels — no downscale-then-upscale.  cfg->scale sizes the
 * overlay's footprint in NES pixels (0.5 = half the source's 24x25 footprint),
 * independent of the source resolution and the window's display scale.
 *
 * The overlay is anchored at Mega Man's "neck" (a screen point derived from the
 * player object), which is also the pivot for rotation.  The source image is
 * left-facing; it is mirrored horizontally when Mega Man faces right.
 */
#ifndef HIPPOMAN_OVERLAY_H
#define HIPPOMAN_OVERLAY_H

#include <stdint.h>
#include <stdlib.h>

/* Reference overlay image size (all head images are 25x25); used only for the
 * default pivot/anchor.  Actual footprints use each image's own dimensions. */
#define HIPPO_REF_W 25
#define HIPPO_REF_H 25

/* Tunable placement, filled from env vars at startup (see hippoman_cfg_init). */
typedef struct HippomanCfg {
    int   enabled;      /* master on/off (toggle with H at runtime)            */
    int   dx;           /* forward X offset (flips with facing)                */
    int   dy;           /* neck Y offset from the player's object Y (up = -)    */
    float rot_deg;      /* rotation about the neck pivot, degrees (CW = +)      */
    float scale;        /* footprint in NES pixels, as a fraction of 24x25     */
    int   flip_invert;  /* 1 => invert the facing->mirror rule (escape hatch)  */
    int   anchor_x;     /* pivot column within the image (default = centre)    */
    int   anchor_y;     /* pivot row within the image (default = bottom edge)  */
} HippomanCfg;

static void hippoman_cfg_init(HippomanCfg *cfg)
{
    const char *v;
    /* Calibration reference: the player object Y ($04A0) sits ~12px above his
     * feet (feet-probe = objY+$0C), i.e. around the waist; his head spans
     * roughly objY-12..objY-2.  Anchoring the image's bottom edge (pivot) at
     * ~objY-2 (the chin/neck) lets the 25px-tall hippo cover his head and
     * extend just above it, while the neck stays the rotation pivot.
     * All of this is env-tunable at runtime (see below). */
    cfg->enabled     = 1;
    cfg->dx          = 1;
    cfg->dy          = 4;                  /* neck/chin pivot, slightly below objY */
    cfg->rot_deg     = 0.0f;
    cfg->scale       = 0.65f;              /* 60% of native 24x25 footprint     */
    cfg->flip_invert = 0;
    cfg->anchor_x    = HIPPO_REF_W / 2;
    cfg->anchor_y    = HIPPO_REF_H;        /* bottom edge = pivot at the neck   */

    if ((v = getenv("MM2_HIPPO"))        != NULL) { cfg->enabled     = atoi(v); }
    if ((v = getenv("MM2_HIPPO_DX"))     != NULL) { cfg->dx          = atoi(v); }
    if ((v = getenv("MM2_HIPPO_DY"))     != NULL) { cfg->dy          = atoi(v); }
    if ((v = getenv("MM2_HIPPO_ROT"))    != NULL) { cfg->rot_deg     = (float)atof(v); }
    if ((v = getenv("MM2_HIPPO_SCALE"))  != NULL) { cfg->scale       = (float)atof(v); }
    if ((v = getenv("MM2_HIPPO_FLIP"))   != NULL) { cfg->flip_invert = atoi(v); }
    if ((v = getenv("MM2_HIPPO_AX"))     != NULL) { cfg->anchor_x    = atoi(v); }
    if ((v = getenv("MM2_HIPPO_AY"))     != NULL) { cfg->anchor_y    = atoi(v); }
    if (cfg->scale < 0.05f) { cfg->scale = 0.05f; }
}

#endif /* HIPPOMAN_OVERLAY_H */
