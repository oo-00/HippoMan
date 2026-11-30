/* mm2_settings.c — see mm2_settings.h. */

#include "mm2_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#ifndef __EMSCRIPTEN__
#ifdef _WIN32
#include <direct.h>
#define MM2_MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define MM2_MKDIR(p) mkdir((p), 0755)
#endif
#endif

/* ── Defaults ─────────────────────────────────────────────────────────────── */

static void bind_key(MM2Settings *s, MM2Action a, SDL_Scancode sc)
{
    int i;
    for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
        if (s->binds[a][i].kind == MM2_BIND_NONE) {
            s->binds[a][i].kind = MM2_BIND_KEY;
            s->binds[a][i].code = (int16_t)sc;
            s->binds[a][i].dir  = 0;
            return;
        }
    }
}

void mm2_settings_defaults(MM2Settings *s)
{
    if (s == NULL) { return; }
    memset(s, 0, sizeof(*s));
    s->volume   = 100;
    s->muted    = 0;
    s->pad_dirs = MM2_DIRS_BOTH;
    /* ON by default -- i.e. the 64-sprite OAM budget is NOT enforced, so sprites
     * stop flickering.  The hardware behaviour is one menu row away for anyone
     * who wants it, and it is measurably a display-only change: with this on,
     * regsweep is 14/14 and all five longsweep baselines still full-match the
     * ROM, and two identical runs stay byte-identical over 268498 frames.  The
     * parity harnesses do not rely on this default either way -- spritesweep
     * pins MM2_NO_SPRITE_LIMIT explicitly on both sides.  The same setting
     * drives MM1 and MM3-MM6 (mm3_video_nolimit; tools/flickersweep.py pins
     * it on both sides there, through the runners' --no-sprite-limit). */
    s->no_sprite_limit = 1;
    s->last_game = 1;          /* PORT_GAME_MM2 */
    s->crt = 0;
    s->hippo = 1;
    s->window_scale = 0;       /* AUTO */
    s->fullscreen = 0;
    s->widescreen = MM2_SCREEN_STANDARD;

    /* The layout the port shipped with, now merely the starting point. */
    bind_key(s, MM2_ACT_UP,      SDL_SCANCODE_UP);
    bind_key(s, MM2_ACT_DOWN,    SDL_SCANCODE_DOWN);
    bind_key(s, MM2_ACT_LEFT,    SDL_SCANCODE_LEFT);
    bind_key(s, MM2_ACT_RIGHT,   SDL_SCANCODE_RIGHT);
    bind_key(s, MM2_ACT_B,       SDL_SCANCODE_Z);
    bind_key(s, MM2_ACT_A,       SDL_SCANCODE_X);
    bind_key(s, MM2_ACT_START,   SDL_SCANCODE_RETURN);
    bind_key(s, MM2_ACT_SELECT,  SDL_SCANCODE_RSHIFT);
    bind_key(s, MM2_ACT_TURBO_B, SDL_SCANCODE_A);

    /* Host commands.  F1 always opens the menu in addition to whatever MENU is
     * bound to (see sdl_main.c) -- that is the one input a player cannot bind
     * away, so a bad remap can always be undone. */
    bind_key(s, MM2_ACT_MENU,     SDL_SCANCODE_ESCAPE);
    bind_key(s, MM2_ACT_MUTE,     SDL_SCANCODE_M);
    bind_key(s, MM2_ACT_VOL_DOWN, SDL_SCANCODE_MINUS);
    bind_key(s, MM2_ACT_VOL_UP,   SDL_SCANCODE_EQUALS);
    bind_key(s, MM2_ACT_HIPPO,    SDL_SCANCODE_H);
    bind_key(s, MM2_ACT_NOFLICKER, SDL_SCANCODE_F);
}

/* Binding classes.  A new binding replaces the action's existing binding of the
 * same class; see mm2_settings_bind. */
enum { BIND_CLASS_KEY = 0, BIND_CLASS_PAD_DIGITAL, BIND_CLASS_PAD_ANALOG };

static int bind_class(const MM2Bind *b)
{
    switch (b->kind) {
        case MM2_BIND_KEY:    return BIND_CLASS_KEY;
        case MM2_BIND_AXIS:   return BIND_CLASS_PAD_ANALOG;
        default:              return BIND_CLASS_PAD_DIGITAL;
    }
}

static int action_is_direction(MM2Action a)
{
    return (a == MM2_ACT_UP || a == MM2_ACT_DOWN ||
            a == MM2_ACT_LEFT || a == MM2_ACT_RIGHT);
}

/* Two bindings collide (the new one evicts the old) when they are the same
 * class -- except on the directions, where digital and analog pad inputs are
 * deliberately allowed to coexist so a d-pad and a stick both steer. */
static int bind_collides(MM2Action a, const MM2Bind *old_b, const MM2Bind *new_b)
{
    int co = bind_class(old_b), cn = bind_class(new_b);
    if (co == cn) { return 1; }
    if (action_is_direction(a)) { return 0; }
    return (co != BIND_CLASS_KEY && cn != BIND_CLASS_KEY);
}

int mm2_bind_enabled(const MM2Settings *s, MM2Action a, const MM2Bind *b)
{
    if (s == NULL || b == NULL) { return 0; }
    if (!action_is_direction(a) || b->kind == MM2_BIND_KEY) { return 1; }
    if (s->pad_dirs == MM2_DIRS_BOTH) { return 1; }
    if (s->pad_dirs == MM2_DIRS_STICK) { return (b->kind == MM2_BIND_AXIS); }
    return (b->kind != MM2_BIND_AXIS);          /* MM2_DIRS_DPAD */
}

const char *mm2_dir_source_name(int src)
{
    switch (src) {
        case MM2_DIRS_DPAD:  return "D-PAD";
        case MM2_DIRS_STICK: return "STICK";
        default:             return "BOTH";
    }
}

/* Translate one SDL_GameController binding into a raw-joystick MM2Bind.
 * Returns 0 when the controller mapping has nothing for that button/axis. */
static int bind_from_ctrl(SDL_GameControllerButtonBind cb, int positive,
                          MM2Bind *out)
{
    switch (cb.bindType) {
        case SDL_CONTROLLER_BINDTYPE_BUTTON:
            out->kind = MM2_BIND_BUTTON;
            out->code = (int16_t)cb.value.button;
            out->dir  = 0;
            return 1;
        case SDL_CONTROLLER_BINDTYPE_AXIS:
            out->kind = MM2_BIND_AXIS;
            out->code = (int16_t)cb.value.axis;
            out->dir  = (int16_t)(positive ? 1 : -1);
            return 1;
        case SDL_CONTROLLER_BINDTYPE_HAT:
            out->kind = MM2_BIND_HAT;
            out->code = (int16_t)cb.value.hat.hat;
            out->dir  = (int16_t)cb.value.hat.hat_mask;
            return 1;
        default:
            return 0;
    }
}

static void add_bind(MM2Settings *s, MM2Action a, const MM2Bind *b)
{
    int i;
    for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
        const MM2Bind *e = &s->binds[a][i];
        if (e->kind == b->kind && e->code == b->code && e->dir == b->dir) {
            return;                      /* already bound */
        }
    }
    for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
        if (s->binds[a][i].kind == MM2_BIND_NONE) {
            s->binds[a][i] = *b;
            return;
        }
    }
}

void mm2_settings_pad_defaults(MM2Settings *s, SDL_GameController *pad)
{
    static const struct { MM2Action act; SDL_GameControllerButton btn; } k_btn[] = {
        { MM2_ACT_UP,     SDL_CONTROLLER_BUTTON_DPAD_UP },
        { MM2_ACT_DOWN,   SDL_CONTROLLER_BUTTON_DPAD_DOWN },
        { MM2_ACT_LEFT,   SDL_CONTROLLER_BUTTON_DPAD_LEFT },
        { MM2_ACT_RIGHT,  SDL_CONTROLLER_BUTTON_DPAD_RIGHT },
        { MM2_ACT_B,      SDL_CONTROLLER_BUTTON_X },
        { MM2_ACT_A,      SDL_CONTROLLER_BUTTON_A },
        { MM2_ACT_START,  SDL_CONTROLLER_BUTTON_START },
        { MM2_ACT_SELECT, SDL_CONTROLLER_BUTTON_BACK }
    };
    size_t i;
    MM2Bind b;

    if (s == NULL || pad == NULL) { return; }

    for (i = 0; i < sizeof(k_btn) / sizeof(k_btn[0]); i++) {
        SDL_GameControllerButtonBind cb =
            SDL_GameControllerGetBindForButton(pad, k_btn[i].btn);
        if (bind_from_ctrl(cb, 1, &b)) { add_bind(s, k_btn[i].act, &b); }
    }
    /* Right trigger -> turbo B, matching the layout the port shipped with. */
    {
        SDL_GameControllerButtonBind cb =
            SDL_GameControllerGetBindForAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        if (bind_from_ctrl(cb, 1, &b)) { add_bind(s, MM2_ACT_TURBO_B, &b); }
    }
    /* Left stick mirrors the d-pad so analog-only pads still steer. */
    {
        SDL_GameControllerButtonBind cx =
            SDL_GameControllerGetBindForAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        SDL_GameControllerButtonBind cy =
            SDL_GameControllerGetBindForAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        if (bind_from_ctrl(cx, 0, &b)) { add_bind(s, MM2_ACT_LEFT,  &b); }
        if (bind_from_ctrl(cx, 1, &b)) { add_bind(s, MM2_ACT_RIGHT, &b); }
        if (bind_from_ctrl(cy, 0, &b)) { add_bind(s, MM2_ACT_UP,    &b); }
        if (bind_from_ctrl(cy, 1, &b)) { add_bind(s, MM2_ACT_DOWN,  &b); }
    }
}

/* ── Naming ───────────────────────────────────────────────────────────────── */

static const char *k_action_names[MM2_ACT_COUNT] = {
    "UP", "DOWN", "LEFT", "RIGHT", "B", "A", "START", "SELECT",
    "TURBO B", "TURBO A",
    "MENU", "MUTE", "VOLUME DOWN", "VOLUME UP", "HIPPO", "NO FLICKER"
};

/* Serialisation keys — lowercase, no spaces. */
static const char *k_action_keys[MM2_ACT_COUNT] = {
    "up", "down", "left", "right", "b", "a", "start", "select",
    "turbo_b", "turbo_a",
    "menu", "mute_toggle", "volume_down", "volume_up", "hippo", "no_flicker"
};

const char *mm2_action_name(MM2Action a)
{
    return (a >= 0 && a < MM2_ACT_COUNT) ? k_action_names[a] : "?";
}

static const char *hat_dir_name(int mask)
{
    switch (mask) {
        case SDL_HAT_UP:    return "UP";
        case SDL_HAT_DOWN:  return "DOWN";
        case SDL_HAT_LEFT:  return "LEFT";
        case SDL_HAT_RIGHT: return "RIGHT";
        default:            return "?";
    }
}

void mm2_bind_name(const MM2Bind *b, char *out, size_t out_len)
{
    if (out == NULL || out_len == 0u) { return; }
    out[0] = '\0';
    if (b == NULL) { return; }

    switch (b->kind) {
        case MM2_BIND_KEY: {
            const char *n = SDL_GetScancodeName((SDL_Scancode)b->code);
            snprintf(out, out_len, "%s", (n != NULL && n[0] != '\0') ? n : "KEY");
            break;
        }
        case MM2_BIND_BUTTON:
            snprintf(out, out_len, "PAD %d", (int)b->code);
            break;
        case MM2_BIND_AXIS:
            snprintf(out, out_len, "AXIS %d%c", (int)b->code,
                     (b->dir < 0) ? '-' : '+');
            break;
        case MM2_BIND_HAT:
            snprintf(out, out_len, "HAT %d %s", (int)b->code,
                     hat_dir_name((int)b->dir));
            break;
        default:
            snprintf(out, out_len, "-");
            break;
    }
    /* The menu font is uppercase-only; SDL returns e.g. "Right Shift". */
    {
        size_t i;
        for (i = 0u; out[i] != '\0'; i++) {
            if (out[i] >= 'a' && out[i] <= 'z') { out[i] = (char)(out[i] - 32); }
        }
    }
}

void mm2_action_binds_name(const MM2Settings *s, MM2Action a,
                           char *out, size_t out_len)
{
    char one[48];
    int  i, first = 1;

    if (out == NULL || out_len == 0u) { return; }
    out[0] = '\0';
    if (s == NULL) { return; }

    for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
        if (s->binds[a][i].kind == MM2_BIND_NONE) { continue; }
        mm2_bind_name(&s->binds[a][i], one, sizeof(one));
        if (!first) { strncat(out, " / ", out_len - strlen(out) - 1u); }
        strncat(out, one, out_len - strlen(out) - 1u);
        first = 0;
    }
    if (first) { snprintf(out, out_len, "-"); }
}

/* ── Editing ──────────────────────────────────────────────────────────────── */

void mm2_settings_clear(MM2Settings *s, MM2Action a)
{
    if (s == NULL || a < 0 || a >= MM2_ACT_COUNT) { return; }
    memset(s->binds[a], 0, sizeof(s->binds[a]));
}

void mm2_settings_bind(MM2Settings *s, MM2Action a, const MM2Bind *b)
{
    int act, i, j;

    if (s == NULL || b == NULL || a < 0 || a >= MM2_ACT_COUNT) { return; }
    if (b->kind == MM2_BIND_NONE) { return; }

    /* One physical input drives one NES button: drop it from everywhere else. */
    for (act = 0; act < MM2_ACT_COUNT; act++) {
        for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
            MM2Bind *e = &s->binds[act][i];
            if (e->kind == b->kind && e->code == b->code && e->dir == b->dir) {
                for (j = i; j < MM2_BINDS_PER_ACTION - 1; j++) {
                    s->binds[act][j] = s->binds[act][j + 1];
                }
                memset(&s->binds[act][MM2_BINDS_PER_ACTION - 1], 0,
                       sizeof(s->binds[act][0]));
                i--;
            }
        }
    }

    /* Evict this action's colliding binding(s), then take the free slot. */
    for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
        if (s->binds[a][i].kind == MM2_BIND_NONE) { continue; }
        if (!bind_collides(a, &s->binds[a][i], b)) { continue; }
        for (j = i; j < MM2_BINDS_PER_ACTION - 1; j++) {
            s->binds[a][j] = s->binds[a][j + 1];
        }
        memset(&s->binds[a][MM2_BINDS_PER_ACTION - 1], 0, sizeof(s->binds[a][0]));
        i--;
    }
    for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
        if (s->binds[a][i].kind == MM2_BIND_NONE) { s->binds[a][i] = *b; return; }
    }
    /* Should be unreachable (eviction always frees a slot), but never lose the
     * player's newest input: drop the oldest. */
    for (i = 0; i < MM2_BINDS_PER_ACTION - 1; i++) {
        s->binds[a][i] = s->binds[a][i + 1];
    }
    s->binds[a][MM2_BINDS_PER_ACTION - 1] = *b;
}

/* ── Serialisation ────────────────────────────────────────────────────────── */

/* Token grammar, one action per line:
 *   <action>=<tok>[,<tok>...]
 *   tok := key:<SDL scancode name>  |  button:<n>
 *        | axis:<n>:<+|->           |  hat:<n>:<up|down|left|right>
 * plus `volume=<0..100>` and `mute=<0|1>`.  Unknown keys are ignored so a file
 * written by a newer build still loads, and a key a file lacks keeps its
 * default, so an older file does too.
 *
 * `format=2` (2026-09-30) added `rom_mm1=` ... `rom_mm6=` and `rom_dir=`, the
 * LOAD ROMS screen's paths; they are written LAST, so an older build, which
 * reads only the first 4 KB, still finds every key it knows before them.  A
 * path's value is the rest of its line, verbatim (spaces kept). */

static int parse_bind(const char *tok, MM2Bind *out)
{
    char kind[16];
    const char *rest;
    const char *colon = strchr(tok, ':');
    size_t klen;

    if (colon == NULL) { return 0; }
    klen = (size_t)(colon - tok);
    if (klen >= sizeof(kind)) { return 0; }
    memcpy(kind, tok, klen);
    kind[klen] = '\0';
    rest = colon + 1;

    memset(out, 0, sizeof(*out));

    if (strcmp(kind, "key") == 0) {
        SDL_Scancode sc = SDL_GetScancodeFromName(rest);
        if (sc == SDL_SCANCODE_UNKNOWN) { return 0; }
        out->kind = MM2_BIND_KEY;
        out->code = (int16_t)sc;
        return 1;
    }
    if (strcmp(kind, "button") == 0) {
        out->kind = MM2_BIND_BUTTON;
        out->code = (int16_t)atoi(rest);
        return 1;
    }
    if (strcmp(kind, "axis") == 0) {
        const char *dir = strchr(rest, ':');
        if (dir == NULL) { return 0; }
        out->kind = MM2_BIND_AXIS;
        out->code = (int16_t)atoi(rest);
        out->dir  = (int16_t)((dir[1] == '-') ? -1 : 1);
        return 1;
    }
    if (strcmp(kind, "hat") == 0) {
        const char *dir = strchr(rest, ':');
        if (dir == NULL) { return 0; }
        out->kind = MM2_BIND_HAT;
        out->code = (int16_t)atoi(rest);
        dir++;
        if      (strcmp(dir, "up")    == 0) { out->dir = SDL_HAT_UP; }
        else if (strcmp(dir, "down")  == 0) { out->dir = SDL_HAT_DOWN; }
        else if (strcmp(dir, "left")  == 0) { out->dir = SDL_HAT_LEFT; }
        else if (strcmp(dir, "right") == 0) { out->dir = SDL_HAT_RIGHT; }
        else { return 0; }
        return 1;
    }
    return 0;
}

static void format_bind(const MM2Bind *b, char *out, size_t out_len)
{
    switch (b->kind) {
        case MM2_BIND_KEY:
            snprintf(out, out_len, "key:%s",
                     SDL_GetScancodeName((SDL_Scancode)b->code));
            break;
        case MM2_BIND_BUTTON:
            snprintf(out, out_len, "button:%d", (int)b->code);
            break;
        case MM2_BIND_AXIS:
            snprintf(out, out_len, "axis:%d:%c", (int)b->code,
                     (b->dir < 0) ? '-' : '+');
            break;
        case MM2_BIND_HAT: {
            const char *d = "up";
            if      (b->dir == SDL_HAT_DOWN)  { d = "down"; }
            else if (b->dir == SDL_HAT_LEFT)  { d = "left"; }
            else if (b->dir == SDL_HAT_RIGHT) { d = "right"; }
            snprintf(out, out_len, "hat:%d:%s", (int)b->code, d);
            break;
        }
        default:
            out[0] = '\0';
            break;
    }
}

/* A path worth writing: set, and one line. */
static int settings_path_ok(const char *p)
{
    return p[0] != '\0' && strchr(p, '\n') == NULL && strchr(p, '\r') == NULL;
}

static void settings_to_text(const MM2Settings *s, char *out, size_t out_len)
{
    char line[256], tok[64];
    int  a, i, first;

    snprintf(out, out_len,
             "# mm2port settings\n"
             "# Edited in-game with F1; hand-edits are read back verbatim.\n"
             "format=2\n"
             "volume=%d\nmute=%d\npad_dirs=%s\nno_sprite_limit=%d\nlast_game=%d\ncrt=%d\nhippo=%d\n"
             "window_scale=%d\nfullscreen=%d\nwidescreen=%d\n",
             s->volume, s->muted ? 1 : 0,
             (s->pad_dirs == MM2_DIRS_DPAD) ? "dpad" :
             (s->pad_dirs == MM2_DIRS_STICK) ? "stick" : "both",
             s->no_sprite_limit ? 1 : 0, s->last_game, s->crt ? 1 : 0,
             s->hippo ? 1 : 0, s->window_scale, s->fullscreen ? 1 : 0, s->widescreen);

    for (a = 0; a < MM2_ACT_COUNT; a++) {
        snprintf(line, sizeof(line), "%s=", k_action_keys[a]);
        first = 1;
        for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
            if (s->binds[a][i].kind == MM2_BIND_NONE) { continue; }
            format_bind(&s->binds[a][i], tok, sizeof(tok));
            if (tok[0] == '\0') { continue; }
            if (!first) { strncat(line, ",", sizeof(line) - strlen(line) - 1u); }
            strncat(line, tok, sizeof(line) - strlen(line) - 1u);
            first = 0;
        }
        strncat(line, "\n", sizeof(line) - strlen(line) - 1u);
        strncat(out, line, out_len - strlen(out) - 1u);
    }

    /* The ROM files (last: see the grammar above). */
    {
        char rl[MM2_ROM_PATH_MAX + 16];
        int  g, any = 0;
        for (g = 1; g < MM2_ROM_SLOTS; g++) {
            if (s->rom_path[g][0] != '\0') { any = 1; }
        }
        if (any || s->rom_dir[0] != '\0') {
            strncat(out, "# ROM files, from LOAD ROMS; a file that has gone leaves its game missing\n",
                    out_len - strlen(out) - 1u);
        }
        for (g = 1; g < MM2_ROM_SLOTS; g++) {
            if (!settings_path_ok(s->rom_path[g])) { continue; }
            snprintf(rl, sizeof(rl), "rom_mm%d=%s\n", g, s->rom_path[g]);
            strncat(out, rl, out_len - strlen(out) - 1u);
        }
        if (settings_path_ok(s->rom_dir)) {
            snprintf(rl, sizeof(rl), "rom_dir=%s\n", s->rom_dir);
            strncat(out, rl, out_len - strlen(out) - 1u);
        }
    }
}

static void settings_from_text(MM2Settings *s, const char *text)
{
    const char *p = text;

    while (*p != '\0') {
        const char *eol = strchr(p, '\n');
        size_t      len = (eol != NULL) ? (size_t)(eol - p) : strlen(p);
        char        line[MM2_ROM_PATH_MAX + 64];
        char       *eq;
        int         truncated = 0;

        if (len >= sizeof(line)) { len = sizeof(line) - 1u; truncated = 1; }
        memcpy(line, p, len);
        line[len] = '\0';
        p = (eol != NULL) ? eol + 1 : p + strlen(p);

        while (len > 0u && line[len - 1u] == '\r') { line[--len] = '\0'; }
        if (line[0] == '#' || line[0] == '\0') { continue; }

        eq = strchr(line, '=');
        if (eq == NULL) { continue; }
        *eq = '\0';

        /* A ROM path: the rest of the line, verbatim. */
        if (strncmp(line, "rom_", 4) == 0) {
            int g = 0;
            if (truncated) { continue; }                 /* never a cut-off path */
            if (strcmp(line, "rom_dir") == 0) {
                snprintf(s->rom_dir, sizeof(s->rom_dir), "%s", eq + 1);
                continue;
            }
            if (strncmp(line, "rom_mm", 6) == 0 && line[6] >= '1' && line[6] <= '6' &&
                line[7] == '\0') {
                g = line[6] - '0';
                snprintf(s->rom_path[g], sizeof(s->rom_path[g]), "%s", eq + 1);
            }
            continue;
        }
        while (len > 0u && line[len - 1u] == ' ') { line[--len] = '\0'; }

        if (strcmp(line, "volume") == 0) {
            int v = atoi(eq + 1);
            s->volume = (v < 0) ? 0 : (v > 100 ? 100 : v);
            continue;
        }
        if (strcmp(line, "mute") == 0) { s->muted = (atoi(eq + 1) != 0); continue; }
        if (strcmp(line, "no_sprite_limit") == 0) {
            s->no_sprite_limit = (atoi(eq + 1) != 0);
            continue;
        }
        if (strcmp(line, "last_game") == 0) { s->last_game = atoi(eq + 1); continue; }
        if (strcmp(line, "crt") == 0) { s->crt = (atoi(eq + 1) != 0); continue; }
        if (strcmp(line, "hippo") == 0) { s->hippo = (atoi(eq + 1) != 0); continue; }
        if (strcmp(line, "widescreen") == 0) {
            int v = atoi(eq + 1);
            s->widescreen = (v < 0 || v >= MM2_SCREEN_COUNT) ? MM2_SCREEN_STANDARD : v;
            continue;
        }
        if (strcmp(line, "window_scale") == 0) {
            int v = atoi(eq + 1);
            s->window_scale = (v < 0 || v > MM2_WINDOW_SCALE_MAX) ? 0 : v;
            continue;
        }
        if (strcmp(line, "fullscreen") == 0) { s->fullscreen = (atoi(eq + 1) != 0); continue; }
        if (strcmp(line, "pad_dirs") == 0) {
            if      (strcmp(eq + 1, "dpad")  == 0) { s->pad_dirs = MM2_DIRS_DPAD; }
            else if (strcmp(eq + 1, "stick") == 0) { s->pad_dirs = MM2_DIRS_STICK; }
            else                                   { s->pad_dirs = MM2_DIRS_BOTH; }
            continue;
        }

        {
            int a;
            for (a = 0; a < MM2_ACT_COUNT; a++) {
                if (strcmp(line, k_action_keys[a]) != 0) { continue; }
                /* An action present in the file replaces its defaults outright,
                 * so a deliberately empty binding stays empty. */
                memset(s->binds[a], 0, sizeof(s->binds[a]));
                {
                    char *tok = eq + 1;
                    while (tok != NULL && *tok != '\0') {
                        char   *comma = strchr(tok, ',');
                        MM2Bind b;
                        if (comma != NULL) { *comma = '\0'; }
                        if (parse_bind(tok, &b)) { add_bind(s, (MM2Action)a, &b); }
                        tok = (comma != NULL) ? comma + 1 : NULL;
                    }
                }
                break;
            }
        }
    }
}

/* ── Storage ──────────────────────────────────────────────────────────────── */

#ifdef __EMSCRIPTEN__

/* No filesystem worth persisting to: keep the same text in localStorage so a
 * reload restores the player's layout. */
const char *mm2_settings_path(void) { return NULL; }

static int store_read(char *out, size_t out_len)
{
    int got = EM_ASM_INT({
        try {
            var v = window.localStorage.getItem('mm2port.settings');
            if (v === null) { return 0; }
            stringToUTF8(v, $0, $1);
            return 1;
        } catch (e) { return 0; }
    }, out, (int)out_len);
    return got;
}

static int store_write(const char *text)
{
    return EM_ASM_INT({
        try {
            window.localStorage.setItem('mm2port.settings', UTF8ToString($0));
            return 1;
        } catch (e) { return 0; }
    }, text);
}

#else

const char *mm2_settings_path(void)
{
    static char path[1024];
    const char *base;

    if (path[0] != '\0') { return path; }

    base = getenv("MM2_CONFIG");            /* explicit override wins */
    if (base != NULL && base[0] != '\0') {
        snprintf(path, sizeof(path), "%s", base);
        return path;
    }
    base = getenv("XDG_CONFIG_HOME");
    if (base != NULL && base[0] != '\0') {
        snprintf(path, sizeof(path), "%s/mm2port/settings.cfg", base);
        return path;
    }
    base = getenv("APPDATA");               /* Windows */
    if (base != NULL && base[0] != '\0') {
        snprintf(path, sizeof(path), "%s\\mm2port\\settings.cfg", base);
        return path;
    }
    base = getenv("HOME");
    if (base == NULL || base[0] == '\0') { base = "."; }
    snprintf(path, sizeof(path), "%s/.config/mm2port/settings.cfg", base);
    return path;
}

static void make_parent_dir(const char *path)
{
    char dir[1024];
    size_t i, last = 0u;

    snprintf(dir, sizeof(dir), "%s", path);
    for (i = 0u; dir[i] != '\0'; i++) {
        if (dir[i] == '/' || dir[i] == '\\') { last = i; }
    }
    if (last == 0u) { return; }
    dir[last] = '\0';
    /* Create each component; ignore "already exists" and any other failure --
     * a save that cannot write is reported by mm2_settings_save's return. */
    for (i = 1u; dir[i] != '\0'; i++) {
        if (dir[i] != '/' && dir[i] != '\\') { continue; }
        dir[i] = '\0';
        (void)MM2_MKDIR(dir);
        dir[i] = '/';
    }
    (void)MM2_MKDIR(dir);
}

static int store_read(char *out, size_t out_len)
{
    FILE  *f = fopen(mm2_settings_path(), "rb");
    size_t n;

    if (f == NULL) { return 0; }
    n = fread(out, 1u, out_len - 1u, f);
    out[n] = '\0';
    fclose(f);
    return 1;
}

static int store_write(const char *text)
{
    FILE *f;

    make_parent_dir(mm2_settings_path());
    f = fopen(mm2_settings_path(), "wb");
    if (f == NULL) { return 0; }
    fputs(text, f);
    fclose(f);
    return 1;
}

#endif /* __EMSCRIPTEN__ */

/* Collapse any same-class duplicates a stored file may carry.  Earlier builds
 * APPENDED bindings instead of replacing within a class, so a configuration
 * written by one of those can hold several pad buttons on one action (and may
 * have pushed the keyboard binding out of the last slot).  Normalising on load
 * applies the current rule to those files instead of making the player notice
 * and re-bind. */
static void settings_normalise(MM2Settings *s)
{
    int a, i, k, j;

    for (a = 0; a < MM2_ACT_COUNT; a++) {
        for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
            if (s->binds[a][i].kind == MM2_BIND_NONE) { continue; }
            for (k = i + 1; k < MM2_BINDS_PER_ACTION; k++) {
                if (s->binds[a][k].kind == MM2_BIND_NONE) { continue; }
                if (!bind_collides((MM2Action)a, &s->binds[a][i], &s->binds[a][k])) {
                    continue;
                }
                for (j = k; j < MM2_BINDS_PER_ACTION - 1; j++) {
                    s->binds[a][j] = s->binds[a][j + 1];
                }
                memset(&s->binds[a][MM2_BINDS_PER_ACTION - 1], 0,
                       sizeof(s->binds[a][0]));
                k--;
            }
        }
    }
}

int mm2_settings_load(MM2Settings *s)
{
    static char text[16384];

    if (s == NULL) { return 0; }
    mm2_settings_defaults(s);
    text[0] = '\0';
    if (!store_read(text, sizeof(text)) || text[0] == '\0') { return 0; }
    settings_from_text(s, text);
    settings_normalise(s);
    return 1;
}

int mm2_settings_save(const MM2Settings *s)
{
    static char text[16384];

    if (s == NULL) { return 0; }
    settings_to_text(s, text, sizeof(text));
    return store_write(text);
}

/* ── The window ───────────────────────────────────────────────────────────── */

#define MM2_WIN_BASE_W 256
#define MM2_WIN_BASE_H 224
#define MM2_WIN_AUTO_MAX 4

int mm2_view_w(const MM2Settings *s)
{
    return (s != NULL && s->widescreen != MM2_SCREEN_STANDARD) ? MM2_WIDE_W : MM2_WIN_BASE_W;
}

static int mm2_window_auto_scale(int base_w)
{
    SDL_Rect r;
    int      sx, sy, sc;
    if (SDL_GetDisplayUsableBounds(0, &r) != 0 || r.w <= 0 || r.h <= 0) { return 3; }
    /* Leave room for the title bar and the frame: the usable bounds already
     * leave out the taskbar/panel, not the window's decorations. */
    sx = r.w / base_w;
    sy = (r.h - 48) / MM2_WIN_BASE_H;
    sc = (sx < sy) ? sx : sy;
    if (sc > MM2_WIN_AUTO_MAX) { sc = MM2_WIN_AUTO_MAX; }
    return (sc < 1) ? 1 : sc;
}

void mm2_window_geometry(const MM2Settings *s, int *w, int *h, Uint32 *flags)
{
#ifdef __EMSCRIPTEN__
    *w = mm2_view_w(s) * 3;
    *h = MM2_WIN_BASE_H * 3;
    *flags = SDL_WINDOW_SHOWN;
#else
    int sc = (s != NULL) ? s->window_scale : 0;
    const char *env = getenv("MM2_WINDOW_SCALE");     /* a run's override (tests, scripts) */
    if (env != NULL && env[0] != '\0') { sc = atoi(env); }
    if (sc <= 0 || sc > MM2_WINDOW_SCALE_MAX) { sc = mm2_window_auto_scale(mm2_view_w(s)); }
    *w = mm2_view_w(s) * sc;
    *h = MM2_WIN_BASE_H * sc;
    *flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
    if (s != NULL && s->fullscreen) { *flags |= SDL_WINDOW_FULLSCREEN_DESKTOP; }
#endif
}

void mm2_window_apply(SDL_Window *win, const MM2Settings *s)
{
#ifdef __EMSCRIPTEN__
    int    w, h;                                    /* the canvas follows the width */
    Uint32 flags;
    if (win == NULL) { return; }
    mm2_window_geometry(s, &w, &h, &flags);
    SDL_SetWindowSize(win, w, h);
#else
    int    w, h;
    Uint32 flags;
    if (win == NULL) { return; }
    mm2_window_geometry(s, &w, &h, &flags);
    if (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) {
        SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
        return;
    }
    SDL_SetWindowFullscreen(win, 0);
    SDL_SetWindowSize(win, w, h);
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
#endif
}
