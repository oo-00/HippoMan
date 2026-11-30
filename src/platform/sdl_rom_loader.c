/* sdl_rom_loader.c -- see sdl_rom_loader.h. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700          /* realpath, getcwd, stat */
#endif

#include "sdl_rom_loader.h"
#include "sdl_ui_font.h"
#include "core/port_rom_id.h"
#include "core/port_rom_loader.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#define getcwd _getcwd
#else
#include <unistd.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define W 256
#define H 240
#define CROP_TOP 8
#define VIS_H 224
#define ROM_MAX_BYTES (1024L * 1024L)  /* the largest Mega Man is 512 KB + a header */
#define FB_VISIBLE 24u

/* ── Small file helpers ──────────────────────────────────────────────────── */

static int path_is_dir(const char *p)
{
    struct stat st;
    return p != NULL && p[0] != '\0' && stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static int path_is_file(const char *p)
{
    struct stat st;
    return p != NULL && p[0] != '\0' && stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

static void path_abs(const char *in, char *out, size_t n)
{
#if defined(_WIN32)
    if (_fullpath(out, in, n) != NULL) { return; }
#elif !defined(__EMSCRIPTEN__)
    char buf[4096];
    if (realpath(in, buf) != NULL && strlen(buf) < n) { snprintf(out, n, "%s", buf); return; }
#endif
    snprintf(out, n, "%s", in);
}

static int is_sep(char c) { return c == '/' || c == '\\'; }

static void path_join(const char *dir, const char *name, char *out, size_t n)
{
    size_t l = strlen(dir);
    snprintf(out, n, "%s%s%s", dir, (l > 0u && is_sep(dir[l - 1u])) ? "" : "/", name);
}

static const char *path_base(const char *p)
{
    const char *b = p, *q;
    for (q = p; *q != '\0'; ++q) { if (is_sep(*q) && q[1] != '\0') { b = q + 1; } }
    return b;
}

/* The parent of dir into out, and the child's name (to put the cursor on). */
static void path_parent(const char *dir, char *out, size_t n, char *child, size_t cn)
{
    char   t[MM2_ROM_PATH_MAX];
    size_t l;
    char  *s = NULL, *q;
    snprintf(t, sizeof t, "%s", dir);
    l = strlen(t);
    while (l > 1u && is_sep(t[l - 1u])) { t[--l] = '\0'; }
    for (q = t; *q != '\0'; ++q) { if (is_sep(*q)) { s = q; } }
    if (child != NULL && cn > 0u) { snprintf(child, cn, "%s", (s != NULL) ? s + 1 : t); }
    if (s == NULL) { snprintf(out, n, "."); return; }
    if (s == t) { snprintf(out, n, "/"); return; }                       /* "/usr" -> "/" */
    if (s == t + 2 && t[1] == ':') { s[1] = '\0'; snprintf(out, n, "%s", t); return; }  /* "C:\x" */
    *s = '\0';
    snprintf(out, n, "%s", t);
}

static int path_has_parent(const char *dir)
{
    size_t l = strlen(dir);
    if (l == 0u) { return 0; }
    if (l == 1u && is_sep(dir[0])) { return 0; }
    if (l <= 3u && dir[1] == ':') { return 0; }                          /* "C:\" */
    return 1;
}

/* The whole file, up to ROM_MAX_BYTES; NULL with a reason. */
static uint8_t *read_rom_file(const char *path, size_t *len, const char **why)
{
    FILE    *f = fopen(path, "rb");
    long     n;
    uint8_t *d;
    *len = 0u;
    if (f == NULL) { *why = "CANNOT OPEN IT"; return NULL; }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f); *why = "CANNOT READ IT"; return NULL;
    }
    if (n > ROM_MAX_BYTES) { fclose(f); *why = "TOO BIG FOR AN NES ROM"; return NULL; }
    d = (uint8_t *)malloc(n > 0 ? (size_t)n : 1u);
    if (d == NULL) { fclose(f); *why = "OUT OF MEMORY"; return NULL; }
    if (fread(d, 1u, (size_t)n, f) != (size_t)n) { free(d); fclose(f); *why = "CANNOT READ IT"; return NULL; }
    fclose(f);
    *len = (size_t)n;
    return d;
}

/* ── The web page's side (web/index.html) ───────────────────────────────── */

#ifdef __EMSCRIPTEN__
/* Files the page took after the game started: written to MEMFS by the page,
 * their paths in Module.mmRomQueue. */
static void web_poll(void)
{
    char buf[512];
    for (;;) {
        int got = EM_ASM_INT({
            var q = Module.mmRomQueue;
            if (!q || q.length === 0) { return 0; }
            stringToUTF8(q.shift(), $0, $1);
            return 1;
        }, buf, (int)sizeof buf);
        if (!got) { break; }
        sdl_rom_queue(buf);
    }
}

/* The page opens its file picker inside the key's own event (a browser opens
 * one for a user's gesture only), when this says the cursor is on a row that
 * picks files. */
static void web_arm(int on)
{
    EM_ASM({ Module.mmRomPickArmed = !!$0; }, on);
}

/* A taken file's game (0: refused): the page stores the bytes it kept for it
 * in IndexedDB, under the game. */
static void web_identified(const char *path, int game)
{
    EM_ASM({ if (Module.mmRomIdentified) { Module.mmRomIdentified(UTF8ToString($0), $1); } },
           path, game);
}

static void web_forget(void)
{
    EM_ASM({ if (Module.mmForgetRoms) { Module.mmForgetRoms(); } });
}

/* For the page, before the game starts: "<game> <verified> <what>". */
EMSCRIPTEN_KEEPALIVE const char *port_rom_describe(const uint8_t *buf, int len)
{
    static char out[128];
    PortRomId id = port_rom_identify(buf, (len > 0) ? (size_t)len : 0u);
    snprintf(out, sizeof out, "%d %d %s", id.game, id.verified, id.what);
    return out;
}
#else
static void web_poll(void) {}
static void web_arm(int on) { (void)on; }
#endif

/* ── State ───────────────────────────────────────────────────────────────── */

#define QUEUE_MAX 32
static char     s_queue[QUEUE_MAX][MM2_ROM_PATH_MAX];
static int      s_nqueue;
static char     s_pending[PORT_ROM_GAMES + 1][MM2_ROM_PATH_MAX];
static unsigned s_gen;

#define LOG_LINES 10
#define LOG_COLS  60
static char s_log[LOG_LINES][LOG_COLS + 1];
static int  s_nlog;

static void log_push(const char *line)
{
    if (s_nlog == LOG_LINES) {
        memmove(s_log[0], s_log[1], sizeof s_log[0] * (LOG_LINES - 1));
        s_nlog--;
    }
    snprintf(s_log[s_nlog++], LOG_COLS + 1, "%s", line);
}

/* A message for the screen (wrapped at word breaks) and stderr. */
static void say(const char *fmt, ...)
{
    char    msg[600];
    const char *p;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    fprintf(stderr, "load roms: %s\n", msg);
    p = msg;
    while (*p != '\0') {
        char   line[LOG_COLS + 1];
        size_t n = strlen(p), cut;
        if (n <= LOG_COLS) { log_push(p); break; }
        cut = LOG_COLS;
        while (cut > 20u && p[cut] != ' ') { --cut; }
        if (p[cut] != ' ') { cut = LOG_COLS; }
        memcpy(line, p, cut);
        line[cut] = '\0';
        log_push(line);
        p += cut;
        while (*p == ' ') { ++p; }
    }
}

unsigned sdl_rom_generation(void) { return s_gen; }

void sdl_rom_queue(const char *path)
{
    if (path == NULL || path[0] == '\0') { return; }
    if (s_nqueue >= QUEUE_MAX) { say("TOO MANY FILES AT ONCE - %s LEFT OUT", path_base(path)); return; }
    snprintf(s_queue[s_nqueue++], MM2_ROM_PATH_MAX, "%s", path);
}

int sdl_rom_queue_waiting(void)
{
    web_poll();
    return s_nqueue;
}

/* ── Taking files ────────────────────────────────────────────────────────── */

static void remember(SdlRomHost *h, int game, const char *path)
{
#ifdef __EMSCRIPTEN__
    (void)h; (void)game; (void)path;            /* the page's IndexedDB keeps them */
#else
    if (h->settings == NULL || strlen(path) >= MM2_ROM_PATH_MAX) { return; }
    if (strcmp(h->settings->rom_path[game], path) == 0) { return; }
    snprintf(h->settings->rom_path[game], MM2_ROM_PATH_MAX, "%s", path);
    if (h->save && !mm2_settings_save(h->settings)) {
        const char *sp = mm2_settings_path();
        fprintf(stderr, "load roms: could not save the settings%s%s\n",
                sp != NULL ? " to " : "", sp != NULL ? sp : "");
    }
#endif
}

int sdl_rom_take_file(SdlRomHost *h, const char *path)
{
    const char *name = path_base(path), *why = NULL;
    char        use[MM2_ROM_PATH_MAX], msg[160];
    size_t      len;
    uint8_t    *data;
    PortRomId   id;
    int         g, r;

    data = read_rom_file(path, &len, &why);
    if (data == NULL) {
        say("%s: %s", name, why);
#ifdef __EMSCRIPTEN__
        web_identified(path, 0);
#endif
        return 0;
    }
    id = port_rom_identify(data, len);
    free(data);
    g = id.game;
    if (g < 1 || g > PORT_ROM_GAMES) {
        say("%s: %s", name, id.what);
#ifdef __EMSCRIPTEN__
        web_identified(path, 0);
#endif
        return 0;
    }
#ifdef __EMSCRIPTEN__
    /* One name a game in MEMFS (the name the start-up looks for, too). */
    snprintf(use, sizeof use, "/mm%d.nes", g);
    if (strcmp(path, use) != 0) { (void)remove(use); (void)rename(path, use); }
    web_identified(path, g);
#else
    path_abs(path, use, sizeof use);
#endif
    if (h->have(h->user, g)) {
        say("%s: %s - ALREADY LOADED", name, id.what);
        remember(h, g, use);
        return g;
    }
    msg[0] = '\0';
    r = h->bind(h->user, g, use, msg, sizeof msg);
    if (r == SDL_ROM_FAILED) {
        say("%s: %s", name, msg[0] != '\0' ? msg : "COULD NOT LOAD IT");
        return 0;
    }
    if (r == SDL_ROM_PENDING) {
        snprintf(s_pending[g], MM2_ROM_PATH_MAX, "%s", use);
        say("%s: %s - READY AT THE GAME SELECT", name, id.what);
    } else {
        s_pending[g][0] = '\0';
        s_gen++;
        say("%s: %s - LOADED", name, id.what);
    }
    remember(h, g, use);
    return g;
}

void sdl_rom_bind_pending(SdlRomHost *h)
{
    int  g;
    char msg[160];
    for (g = 1; g <= PORT_ROM_GAMES; ++g) {
        if (s_pending[g][0] == '\0') { continue; }
        if (!h->have(h->user, g)) {
            msg[0] = '\0';
            if (h->bind(h->user, g, s_pending[g], msg, sizeof msg) == SDL_ROM_BOUND) {
                s_gen++;
                fprintf(stderr, "load roms: %s loaded\n", port_rom_game_name(g));
            } else if (msg[0] != '\0') {
                fprintf(stderr, "load roms: %s: %s\n", port_rom_game_name(g), msg);
            }
        }
        s_pending[g][0] = '\0';
    }
}

static int take_queue(SdlRomHost *h)
{
    int took = 0;
    web_poll();
    while (s_nqueue > 0) {
        char p[MM2_ROM_PATH_MAX];
        snprintf(p, sizeof p, "%s", s_queue[0]);
        memmove(s_queue[0], s_queue[1], sizeof s_queue[0] * (size_t)(QUEUE_MAX - 1));
        s_nqueue--;
        if (path_is_dir(p)) { (void)sdl_rom_scan_dir(h, p); }   /* a folder dropped: scan it */
        else { (void)sdl_rom_take_file(h, p); }
        took = 1;
    }
    return took;
}

int sdl_rom_scan_dir(SdlRomHost *h, const char *dir)
{
    char        best[PORT_ROM_GAMES + 1][MM2_ROM_PATH_MAX];
    char        bestname[PORT_ROM_GAMES + 1][PORT_FB_NAME_MAX];
    int         bestv[PORT_ROM_GAMES + 1];
    int         g, found = 0, others = 0, taken = 0;
    DIR        *d;
    struct dirent *de;

    memset(best, 0, sizeof best);
    memset(bestname, 0, sizeof bestname);
    memset(bestv, 0, sizeof bestv);
    d = opendir(dir);
    if (d == NULL) { say("CANNOT OPEN THE FOLDER %s", dir); return 0; }
    while ((de = readdir(d)) != NULL) {
        char        p[MM2_ROM_PATH_MAX];
        struct stat st;
        size_t      len;
        uint8_t    *data;
        const char *why;
        PortRomId   id;
        if (de->d_name[0] == '.') { continue; }
        path_join(dir, de->d_name, p, sizeof p);
        if (stat(p, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 16 || st.st_size > ROM_MAX_BYTES) {
            continue;
        }
        data = read_rom_file(p, &len, &why);
        if (data == NULL) { continue; }
        if (len < 4u || memcmp(data, "NES\x1A", 4) != 0) { free(data); continue; }   /* not a ROM at all */
        id = port_rom_identify(data, len);
        free(data);
        if (id.game < 1 || id.game > PORT_ROM_GAMES) { others++; continue; }
        g = id.game;
        /* the best dump of each game: a verified one, then by name */
        if (best[g][0] == '\0' || (id.verified && !bestv[g]) ||
            (id.verified == bestv[g] && strcmp(de->d_name, bestname[g]) < 0)) {
            snprintf(best[g], MM2_ROM_PATH_MAX, "%s", p);
            snprintf(bestname[g], PORT_FB_NAME_MAX, "%s", de->d_name);
            bestv[g] = id.verified;
        }
    }
    closedir(d);
    for (g = 1; g <= PORT_ROM_GAMES; ++g) { if (best[g][0] != '\0') { found++; } }
    say("FOLDER %s: %d GAME%s FOUND", path_base(dir), found, found == 1 ? "" : "S");
    for (g = 1; g <= PORT_ROM_GAMES; ++g) {
        if (best[g][0] != '\0' && sdl_rom_take_file(h, best[g]) == g) { taken++; }
    }
    if (others > 0) {
        say("%d OTHER NES FILE%s NOT RECOGNISED", others, others == 1 ? "" : "S");
    }
#ifndef __EMSCRIPTEN__
    if (h->settings != NULL) {
        char full[MM2_ROM_PATH_MAX];
        path_abs(dir, full, sizeof full);
        if (strcmp(h->settings->rom_dir, full) != 0) {
            snprintf(h->settings->rom_dir, MM2_ROM_PATH_MAX, "%s", full);
            if (h->save) { (void)mm2_settings_save(h->settings); }
        }
    }
#endif
    return taken;
}

void sdl_rom_env_scan(SdlRomHost *h)
{
    static int done;
    const char *d = getenv("MM2_LOADER_SCAN");
    if (done || d == NULL || d[0] == '\0') { return; }
    done = 1;
    (void)sdl_rom_scan_dir(h, d);
}

/* ── Start-up paths ─────────────────────────────────────────────────────── */

const char *sdl_rom_startup_path(int game, const char *explicit_path, const char *def)
{
    static char        out[PORT_ROM_GAMES + 1][MM2_ROM_PATH_MAX];
    static MM2Settings st;
    if (explicit_path != NULL && explicit_path[0] != '\0') { return explicit_path; }
    if (path_is_file(def)) { return def; }
    if (game >= 1 && game <= PORT_ROM_GAMES && getenv("MM2_INPUT_TAPE") == NULL) {
        (void)mm2_settings_load(&st);            /* each time: the start-up screen may just have saved */
        if (path_is_file(st.rom_path[game])) {
            snprintf(out[game], MM2_ROM_PATH_MAX, "%s", st.rom_path[game]);
            return out[game];
        }
    }
    return def;
}

/* ── The screen ──────────────────────────────────────────────────────────── */

/* Every word on these screens goes through here: the one place the font is
 * chosen.  The port's own 3x5 font (sdl_ui_font.h), which needs no ROM, so
 * the screen works with none loaded (the boot select, drawn once a game is
 * there, takes the latest loaded game's font: port_font.h). */
static int loader_text(uint8_t *rgba, int x, int y, const char *s,
                       uint8_t r, uint8_t g, uint8_t b)
{
    return ui_text(rgba, x, y, s, r, g, b);
}

enum { SCR_LIST = 0, SCR_BROWSE };
enum { FB_FILES = 0, FB_FOLDER };

static PortFbEntry     s_fb_store[1024];
static PortFileBrowser s_fb;
static char            s_fb_dir[MM2_ROM_PATH_MAX];
static int             s_fb_mode;
static int             s_fb_game;                 /* the game looked for (0: any) */

static int fb_load(const char *dir, const char *select)
{
    DIR           *d = opendir(dir);
    struct dirent *de;
    if (d == NULL) { say("CANNOT OPEN THE FOLDER %s", dir); return 0; }
    snprintf(s_fb_dir, sizeof s_fb_dir, "%s", dir);
    port_fb_begin(&s_fb, path_has_parent(dir));
    while ((de = readdir(d)) != NULL) {
        char p[MM2_ROM_PATH_MAX];
        if (de->d_name[0] == '.') { continue; }
        path_join(dir, de->d_name, p, sizeof p);
        (void)port_fb_add(&s_fb, de->d_name, path_is_dir(p));
    }
    closedir(d);
    port_fb_end(&s_fb, select);
    s_fb.top = (s_fb.cursor >= FB_VISIBLE) ? s_fb.cursor - FB_VISIBLE / 2u : 0u;
    return 1;
}

static void fb_open(SdlRomHost *h, int mode, int game)
{
    char start[MM2_ROM_PATH_MAX];
    s_fb_mode = mode;
    s_fb_game = game;
    port_fb_init(&s_fb, s_fb_store, (unsigned)(sizeof s_fb_store / sizeof s_fb_store[0]));
    start[0] = '\0';
    if (s_fb_dir[0] != '\0' && path_is_dir(s_fb_dir)) {
        snprintf(start, sizeof start, "%s", s_fb_dir);
    } else if (h->settings != NULL && path_is_dir(h->settings->rom_dir)) {
        snprintf(start, sizeof start, "%s", h->settings->rom_dir);
    } else if (getcwd(start, sizeof start) == NULL) {
        snprintf(start, sizeof start, ".");
    }
    if (!fb_load(start, NULL)) { (void)fb_load(".", NULL); }
}

static void remember_dir(SdlRomHost *h, const char *dir)
{
#ifndef __EMSCRIPTEN__
    char full[MM2_ROM_PATH_MAX];
    if (h->settings == NULL) { return; }
    path_abs(dir, full, sizeof full);
    if (strcmp(h->settings->rom_dir, full) == 0) { return; }
    snprintf(h->settings->rom_dir, MM2_ROM_PATH_MAX, "%s", full);
    if (h->save) { (void)mm2_settings_save(h->settings); }
#else
    (void)h; (void)dir;
#endif
}

/* An event as a screen input, or -1.  *key: it came from the keyboard. */
static int map_input(const SDL_Event *e, int *key)
{
    static int axis_prev[2];
    *key = 0;
    if (e->type == SDL_KEYDOWN) {
        *key = 1;
        switch (e->key.keysym.scancode) {
        case SDL_SCANCODE_UP:       return PORT_RL_IN_UP;
        case SDL_SCANCODE_DOWN:     return PORT_RL_IN_DOWN;
        case SDL_SCANCODE_LEFT:     return PORT_RL_IN_LEFT;
        case SDL_SCANCODE_RIGHT:    return PORT_RL_IN_RIGHT;
        case SDL_SCANCODE_PAGEUP:   return PORT_RL_IN_PAGE_UP;
        case SDL_SCANCODE_PAGEDOWN: return PORT_RL_IN_PAGE_DOWN;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
        case SDL_SCANCODE_SPACE:    return PORT_RL_IN_OK;
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_F1:       return PORT_RL_IN_BACK;
        case SDL_SCANCODE_BACKSPACE: return PORT_RL_IN_LEFT;   /* the browser: up a folder */
        default:                    return -1;
        }
    }
    /* The pad, raw (like the settings menu): hat or stick to move, button 1
     * back, any other button OK. */
    if (e->type == SDL_JOYHATMOTION) {
        if (e->jhat.value & SDL_HAT_UP)    { return PORT_RL_IN_UP; }
        if (e->jhat.value & SDL_HAT_DOWN)  { return PORT_RL_IN_DOWN; }
        if (e->jhat.value & SDL_HAT_LEFT)  { return PORT_RL_IN_LEFT; }
        if (e->jhat.value & SDL_HAT_RIGHT) { return PORT_RL_IN_RIGHT; }
        return -1;
    }
    if (e->type == SDL_JOYAXISMOTION && e->jaxis.axis < 2) {
        int a = e->jaxis.axis, v = e->jaxis.value;
        int now = (v > MM2_AXIS_ON) ? 1 : (v < -MM2_AXIS_ON) ? -1 : 0;
        int was = axis_prev[a];
        axis_prev[a] = now;
        if (now == 0 || now == was) { return -1; }
        if (a == 1) { return (now < 0) ? PORT_RL_IN_UP : PORT_RL_IN_DOWN; }
        return (now < 0) ? PORT_RL_IN_LEFT : PORT_RL_IN_RIGHT;
    }
    if (e->type == SDL_JOYBUTTONDOWN) {
        return (e->jbutton.button == 1) ? PORT_RL_IN_BACK : PORT_RL_IN_OK;
    }
    return -1;
}

/* s, or its last max-3 characters after "..." */
static void fit(char *out, size_t n, const char *s, size_t max)
{
    size_t l = strlen(s);
    if (l <= max) { snprintf(out, n, "%s", s); return; }
    snprintf(out, n, "...%s", s + (l - (max - 3u)));
}

static void game_states(SdlRomHost *h, uint8_t st[PORT_ROM_GAMES + 1])
{
    int g;
    st[0] = 0u;
    for (g = 1; g <= PORT_ROM_GAMES; ++g) {
        st[g] = h->have(h->user, g) ? (uint8_t)PORT_RL_LOADED
              : (s_pending[g][0] != '\0') ? (uint8_t)PORT_RL_PENDING : (uint8_t)PORT_RL_MISSING;
    }
}

static void draw_log(uint8_t *w, int y, int lines)
{
    int i, first = (s_nlog > lines) ? s_nlog - lines : 0;
    for (i = first; i < s_nlog; ++i, y += 7) {
        int last = (i == s_nlog - 1);
        loader_text(w, 8, y, s_log[i], last ? 230u : 170u, last ? 230u : 170u, last ? 180u : 150u);
    }
}

static void draw_list(uint8_t *w, SdlRomHost *h, const PortRomLoader *rl)
{
    char     label[64], value[64], line[80];
    unsigned i;
    int      y = 23;
    const PortRlRow *cur = &rl->rows[rl->cursor];

    loader_text(w, 8, 12, h->boot ? "HIPPO MAN - LOAD ROMS" : "LOAD ROMS", 255u, 255u, 255u);
    ui_fill(w, 8, 19, 240, 1, 120u, 120u, 120u);
    for (i = 0u; i < rl->nrows; ++i) {
        const PortRlRow *r = &rl->rows[i];
        int sel = (i == rl->cursor);
        uint8_t cr = sel ? 255u : 190u, cg = sel ? 220u : 190u, cb = sel ? 0u : 190u;
        if (r->kind == PORT_RL_ROW_GAP) { y += 4; continue; }
        if (sel) { ui_fill(w, 4, y - 1, 248, UI_GLYPH_H + 2, 40u, 40u, 90u); }
        port_rl_row_text(rl, i, label, sizeof label, value, sizeof value);
        loader_text(w, 10, y, label, cr, cg, cb);
        if (r->kind == PORT_RL_ROW_GAME) {
            uint8_t s = rl->state[r->game];
            if (s == PORT_RL_LOADED)       { loader_text(w, 96, y, value, 110u, 230u, 110u); }
            else if (s == PORT_RL_PENDING) { loader_text(w, 96, y, value, 255u, 200u, 80u); }
            else                           { loader_text(w, 96, y, value, 150u, 150u, 150u); }
        }
        y += 8;
    }
    ui_fill(w, 8, y + 1, 240, 1, 120u, 120u, 120u);
    y += 5;
    /* The row under the cursor: where its file is, or what the action does. */
    line[0] = '\0';
    if (cur->kind == PORT_RL_ROW_GAME) {
        const char *p = s_pending[cur->game][0] != '\0' ? s_pending[cur->game] : "";
#ifndef __EMSCRIPTEN__
        if (p[0] == '\0' && h->settings != NULL) { p = h->settings->rom_path[cur->game]; }
#endif
        if (p[0] != '\0' && rl->state[cur->game] != PORT_RL_MISSING) {
            char t[64];
            fit(t, sizeof t, p, 56u);
            snprintf(line, sizeof line, "FILE %s", t);
        } else if (rl->state[cur->game] == PORT_RL_MISSING) {
            snprintf(line, sizeof line, "NEEDS %s (USA) - ANY FILE NAME", port_rom_game_name(cur->game));
        }
    } else if (cur->kind == PORT_RL_ROW_SCAN) {
        snprintf(line, sizeof line, "PICK A FOLDER: EVERY MEGA MAN ROM IN IT IS LOADED");
    } else if (cur->kind == PORT_RL_ROW_PICK) {
        snprintf(line, sizeof line, "SEVERAL FILES AT ONCE - THEY STAY IN THIS BROWSER ONLY");
    }
    if (line[0] != '\0') { loader_text(w, 8, y, line, 140u, 170u, 200u); }
    y += 10;
    draw_log(w, y, (206 - y) / 7);
#ifdef __EMSCRIPTEN__
    loader_text(w, 8, 212, "OR DROP ROM FILES ON THE PAGE, ANY TIME", 160u, 160u, 160u);
#else
    loader_text(w, 8, 212, "OR DROP ROM FILES ON THIS WINDOW, ANY TIME", 160u, 160u, 160u);
#endif
    loader_text(w, 8, 220, h->boot ? "ARROWS MOVE  ENTER SELECT  ESC QUIT"
                               : "ARROWS MOVE  ENTER SELECT  ESC BACK", 160u, 160u, 160u);
}

static void draw_browser(uint8_t *w)
{
    char     t[80], name[80], title[80];
    unsigned r, rows = port_fb_rows(&s_fb);
    int      y = 31;

    snprintf(title, sizeof title, "%s%s%s",
             (s_fb_mode == FB_FOLDER) ? "PICK A FOLDER TO SCAN" : "PICK A ROM FILE",
             s_fb_game ? " - FOR " : "", s_fb_game ? port_rom_game_name(s_fb_game) : "");
    loader_text(w, 8, 12, title, 255u, 255u, 255u);
    fit(t, sizeof t, s_fb_dir, 62u);
    loader_text(w, 8, 20, t, 140u, 170u, 200u);
    ui_fill(w, 8, 27, 240, 1, 120u, 120u, 120u);
    for (r = s_fb.top; r < rows && r < s_fb.top + FB_VISIBLE; ++r, y += 7) {
        int sel = (r == s_fb.cursor);
        uint8_t cr, cg, cb;
        port_fb_row_text(&s_fb, r, t, sizeof t);
        fit(name, sizeof name, t, 60u);
        if (r == 0u)                              { cr = 255u; cg = 220u; cb = 120u; }
        else if (s_fb.entries[r - 1u].is_dir)     { cr = 150u; cg = 200u; cb = 255u; }
        else                                      { cr = 225u; cg = 225u; cb = 225u; }
        if (sel) { ui_fill(w, 4, y - 1, 248, UI_GLYPH_H + 2, 40u, 40u, 90u); cr = 255u; cg = 220u; cb = 0u; }
        loader_text(w, 10, y, name, cr, cg, cb);
    }
    if (rows == 1u) { loader_text(w, 10, y, "(NO FOLDERS OR .NES FILES HERE)", 150u, 150u, 150u); }
    if (s_fb.truncated) { loader_text(w, 10, 199, "(TOO MANY ENTRIES - NOT ALL SHOWN)", 150u, 150u, 150u); }
    ui_fill(w, 8, 202, 240, 1, 120u, 120u, 120u);
    if (s_nlog > 0) { loader_text(w, 8, 205, s_log[s_nlog - 1], 230u, 230u, 180u); }
    loader_text(w, 8, 213, "ENTER OPEN  LEFT UP A FOLDER  PGUP PGDN PAGE", 160u, 160u, 160u);
    loader_text(w, 8, 221, "ESC BACK  (FILES DROPPED ON THE WINDOW WORK TOO)", 160u, 160u, 160u);
}

/* MM2_LOADER_SHOT=<file.ppm>: the screen as drawn (the visible 256x224),
 * then back -- a test's (MM2_LOADER_SHOT_BROWSE=1: the file browser's). */
static int shot(const uint8_t *rgba)
{
    const char *p = getenv("MM2_LOADER_SHOT");
    FILE *f;
    int x, y;
    if (p == NULL || p[0] == '\0') { return 0; }
    f = fopen(p, "wb");
    if (f != NULL) {
        fprintf(f, "P6\n%d %d\n255\n", W, VIS_H);
        for (y = CROP_TOP; y < CROP_TOP + VIS_H; ++y) {
            for (x = 0; x < W; ++x) { fwrite(rgba + ((size_t)y * W + (size_t)x) * 4u, 1u, 3u, f); }
        }
        fclose(f);
    }
    return 1;
}

static void present(SdlRomHost *h, const uint8_t *rgba)
{
    const SDL_Rect vis = { 0, CROP_TOP, W, VIS_H };
    const SDL_Rect dst = { h->view_x, 0, W, VIS_H };
    SDL_UpdateTexture(h->texture, NULL, rgba, W * 4);
    SDL_RenderClear(h->renderer);
    SDL_RenderCopy(h->renderer, h->texture, &vis, &dst);
    SDL_RenderPresent(h->renderer);
}

int sdl_rom_loader_run(SdlRomHost *h, const uint8_t *bg, int focus)
{
    static uint8_t back[(size_t)W * H * 4u], work[(size_t)W * H * 4u];
    PortRomLoader  rl;
    uint8_t        st[PORT_ROM_GAMES + 1];
    unsigned       flags = 0u;
    size_t         i;
    int            screen = SCR_LIST, quit = 0, done = 0;

    if (h == NULL) { return 0; }
    if (h->renderer == NULL || h->texture == NULL) {        /* headless: no screen */
        (void)take_queue(h);
        return 0;
    }
    if (bg != NULL) { memcpy(back, bg, sizeof back); }
    else            { memset(back, 0, sizeof back); }
    for (i = 0u; i < sizeof back; i += 4u) {                /* dimmed, as the settings menu */
        back[i] = (uint8_t)(back[i] / 5u);
        back[i + 1u] = (uint8_t)(back[i + 1u] / 5u);
        back[i + 2u] = (uint8_t)(back[i + 2u] / 5u);
        back[i + 3u] = 255u;
    }
#ifdef __EMSCRIPTEN__
    flags |= PORT_RL_WEB;
#endif
    if (h->boot) { flags |= PORT_RL_BOOT; }
    game_states(h, st);
    port_rl_init(&rl, st, flags, focus);
    s_nlog = 0;
    if (h->boot) {
        say("GIVE THE PORT ANY MEGA MAN ROM YOU OWN (1 TO 6, USA) TO START.");
        say("DROP THEM ON THIS WINDOW, OR BROWSE FOR THEM OR A FOLDER OF THEM.");
    } else if (focus >= 1 && focus <= PORT_ROM_GAMES && st[focus] == PORT_RL_MISSING) {
        say("%s NEEDS ITS ROM: PICK THE FILE, OR DROP IT HERE", port_rom_game_name(focus));
    }

    {
        const char *sb = getenv("MM2_LOADER_SHOT_BROWSE");
        if (sb != NULL && sb[0] == '1') { fb_open(h, FB_FILES, focus); screen = SCR_BROWSE; }
    }
    while (!done) {
        SDL_Event e;
        int       key;
        (void)take_queue(h);
        game_states(h, st);
        for (i = 1u; i <= PORT_ROM_GAMES; ++i) { port_rl_set_state(&rl, (int)i, st[i]); }
        if (h->boot) {                                       /* any game given: start */
            int g, any = 0;
            for (g = 1; g <= PORT_ROM_GAMES; ++g) { any |= h->have(h->user, g); }
            if (any) { break; }
        }
        web_arm(screen == SCR_LIST && port_rl_cursor_picks(&rl));

        while (!done && SDL_PollEvent(&e)) {
            int in;
            if (e.type == SDL_QUIT) { quit = 1; done = 1; break; }
            if (e.type == SDL_DROPFILE) {
                if (e.drop.file != NULL) { sdl_rom_queue(e.drop.file); SDL_free(e.drop.file); }
                screen = SCR_LIST;
                continue;
            }
            in = map_input(&e, &key);
            if (in < 0) { continue; }
            if (screen == SCR_LIST) {
                int g = 0;
                PortRlAction a = port_rl_input(&rl, (PortRlInput)in, &g);
                switch (a) {
                case PORT_RL_ACT_LOAD:
                case PORT_RL_ACT_BROWSE:
                case PORT_RL_ACT_PICK:
#ifdef __EMSCRIPTEN__
                    if (key) { say("CHOOSE THE FILES IN THE BROWSER'S WINDOW (SEVERAL AT ONCE IS FINE)"); }
                    else     { say("A PAD CANNOT OPEN THE BROWSER'S FILE PICKER: PRESS ENTER, OR CLICK THE GAME"); }
#else
                    fb_open(h, FB_FILES, g);
                    screen = SCR_BROWSE;
#endif
                    break;
                case PORT_RL_ACT_SCAN:
                    fb_open(h, FB_FOLDER, 0);
                    screen = SCR_BROWSE;
                    break;
                case PORT_RL_ACT_FORGET: {
#ifdef __EMSCRIPTEN__
                    web_forget();
                    say("FORGOT THE ROMS STORED IN THIS BROWSER. THE GAMES LOADED NOW STAY UNTIL THE PAGE CLOSES.");
#else
                    int k;
                    if (h->settings != NULL) {
                        for (k = 1; k <= PORT_ROM_GAMES; ++k) { h->settings->rom_path[k][0] = '\0'; }
                        if (h->save) { (void)mm2_settings_save(h->settings); }
                    }
                    say("FORGOT THE SAVED ROM LOCATIONS. THE GAMES LOADED NOW STAY UNTIL YOU QUIT.");
#endif
                    break;
                }
                case PORT_RL_ACT_BACK:
                    done = 1;
                    if (h->boot) { quit = 1; }
                    break;
                default:
                    break;
                }
            } else {
                unsigned idx = 0u;
                char     p[MM2_ROM_PATH_MAX], child[PORT_FB_NAME_MAX];
                PortFbAction a = port_fb_input(&s_fb, (PortRlInput)in, FB_VISIBLE, &idx);
                switch (a) {
                case PORT_FB_UP:
                    if (path_has_parent(s_fb_dir)) {
                        path_parent(s_fb_dir, p, sizeof p, child, sizeof child);
                        (void)fb_load(p, child);
                    }
                    break;
                case PORT_FB_OPEN_DIR:
                    path_join(s_fb_dir, s_fb.entries[idx].name, p, sizeof p);
                    (void)fb_load(p, NULL);
                    break;
                case PORT_FB_OPEN_FILE:
                    path_join(s_fb_dir, s_fb.entries[idx].name, p, sizeof p);
                    remember_dir(h, s_fb_dir);
                    (void)sdl_rom_take_file(h, p);
                    screen = SCR_LIST;
                    break;
                case PORT_FB_SCAN:
                    snprintf(p, sizeof p, "%s", s_fb_dir);
                    (void)sdl_rom_scan_dir(h, p);
                    screen = SCR_LIST;
                    break;
                case PORT_FB_CANCEL:
                    screen = SCR_LIST;
                    break;
                default:
                    break;
                }
            }
        }
        if (done) { break; }

        memcpy(work, back, sizeof work);
        if (screen == SCR_LIST) { draw_list(work, h, &rl); }
        else                    { draw_browser(work); }
        if (shot(work)) { quit = h->boot; break; }
        present(h, work);
#ifdef __EMSCRIPTEN__
        emscripten_sleep(16);
#else
        SDL_Delay(16);
#endif
    }
    web_arm(0);
    return quit;
}

/* ── Start-up with no ROM at all ─────────────────────────────────────────── */

static char        s_boot_path[PORT_ROM_GAMES + 1][MM2_ROM_PATH_MAX];
static MM2Settings s_boot_settings;

static int boot_count(void)
{
    int g, n = 0;
    for (g = 1; g <= PORT_ROM_GAMES; ++g) { n += (s_boot_path[g][0] != '\0'); }
    return n;
}

static int boot_have(void *user, int game)
{
    (void)user;
    return game >= 1 && game <= PORT_ROM_GAMES && s_boot_path[game][0] != '\0';
}

static int boot_bind(void *user, int game, const char *path, char *msg, size_t n)
{
    (void)user; (void)msg; (void)n;
    if (game >= 1 && game <= PORT_ROM_GAMES) {      /* loaded as the port starts */
        snprintf(s_boot_path[game], sizeof s_boot_path[game], "%s", path);
    }
    return SDL_ROM_BOUND;
}

const char *sdl_rom_bootstrap_path(int game)
{
    if (game < 1 || game > PORT_ROM_GAMES || s_boot_path[game][0] == '\0') { return NULL; }
    return s_boot_path[game];
}

int sdl_rom_bootstrap(void)
{
    SdlRomHost    h;
    const char   *vd = getenv("SDL_VIDEODRIVER");
    int           headless = getenv("MM2_HEADLESS") != NULL || (vd != NULL && strcmp(vd, "dummy") == 0);
    SDL_Window   *win = NULL;
    SDL_Joystick *joy = NULL;
    int           quit;

    /* MM2_LOADER_WINDOW=1 (a test's): the screen even on SDL's dummy video
     * driver, so MM2_LOADER_SHOT can take it (then it quits). */
    if (getenv("MM2_LOADER_WINDOW") != NULL && getenv("MM2_HEADLESS") == NULL) { headless = 0; }
    memset(s_boot_path, 0, sizeof s_boot_path);
    (void)mm2_settings_load(&s_boot_settings);
    memset(&h, 0, sizeof h);
    h.have = boot_have;
    h.bind = boot_bind;
    h.settings = &s_boot_settings;
    h.save = (getenv("MM2_INPUT_TAPE") == NULL);
    h.boot = 1;

    if (!headless) {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_JOYSTICK) != 0) {
            fprintf(stderr, "sdl_main: SDL_Init failed: %s\n", SDL_GetError());
            headless = 1;
        }
    }
    if (headless) {
        sdl_rom_env_scan(&h);
        if (boot_count() > 0) { return boot_count(); }
        fprintf(stderr,
                "sdl_main: no Mega Man ROM found.  Put your ROMs (Mega Man 1-6, USA) in this\n"
                "  folder, pass their paths (mm2_sdl <file>...), or start the game with a window\n"
                "  and drop them there (or browse for them): the port remembers where they are.\n");
        return 0;
    }
    SDL_JoystickEventState(SDL_ENABLE);
    {
        int    win_w, win_h;
        Uint32 flags;
        mm2_window_geometry(&s_boot_settings, &win_w, &win_h, &flags);
        win = SDL_CreateWindow("Hippo Man - Load ROMs", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               win_w, win_h, flags);
    }
    if (win != NULL) { h.renderer = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC); }
    if (win != NULL && h.renderer == NULL) { h.renderer = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE); }
    if (h.renderer != NULL) {
        SDL_RenderSetLogicalSize(h.renderer, W, VIS_H);
        h.texture = SDL_CreateTexture(h.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, W, H);
    }
    if (h.texture == NULL) {
        fprintf(stderr, "sdl_main: no Mega Man ROM found, and no window for LOAD ROMS: %s\n",
                SDL_GetError());
        if (h.renderer != NULL) { SDL_DestroyRenderer(h.renderer); }
        if (win != NULL) { SDL_DestroyWindow(win); }
        return 0;
    }
    if (SDL_NumJoysticks() > 0) { joy = SDL_JoystickOpen(0); }
    quit = sdl_rom_loader_run(&h, NULL, 0);
    if (joy != NULL) { SDL_JoystickClose(joy); }
    SDL_DestroyTexture(h.texture);
    SDL_DestroyRenderer(h.renderer);
    SDL_DestroyWindow(win);
    return quit ? 0 : boot_count();
}
