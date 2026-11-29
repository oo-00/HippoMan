/* port_rom_loader.c -- see port_rom_loader.h.  The words are the port's own. */
#include "port_rom_loader.h"

#include <stdio.h>
#include <string.h>

/* ── The list ─────────────────────────────────────────────────────────────── */

static void rl_add(PortRomLoader *rl, uint8_t kind, uint8_t game)
{
    if (rl->nrows >= PORT_RL_MAX_ROWS) { return; }
    rl->rows[rl->nrows].kind = kind;
    rl->rows[rl->nrows].game = game;
    rl->nrows++;
}

void port_rl_init(PortRomLoader *rl, const uint8_t state[PORT_ROM_GAMES + 1],
                  unsigned flags, int focus)
{
    unsigned g, i;
    if (rl == NULL) { return; }
    memset(rl, 0, sizeof *rl);
    rl->flags = (uint8_t)flags;
    for (g = 1u; g <= PORT_ROM_GAMES; ++g) {
        rl->state[g] = (state != NULL) ? state[g] : (uint8_t)PORT_RL_MISSING;
        rl_add(rl, PORT_RL_ROW_GAME, (uint8_t)g);
    }
    rl_add(rl, PORT_RL_ROW_GAP, 0u);
    if (flags & PORT_RL_WEB) {
        rl_add(rl, PORT_RL_ROW_PICK, 0u);
    } else {
        rl_add(rl, PORT_RL_ROW_BROWSE, 0u);
        rl_add(rl, PORT_RL_ROW_SCAN, 0u);
    }
    rl_add(rl, PORT_RL_ROW_FORGET, 0u);
    rl_add(rl, PORT_RL_ROW_BACK, 0u);

    rl->cursor = (uint8_t)(PORT_ROM_GAMES + 1u);          /* the first action */
    if (focus >= 1 && focus <= PORT_ROM_GAMES) {
        for (i = 0u; i < rl->nrows; ++i) {
            if (rl->rows[i].kind == PORT_RL_ROW_GAME && rl->rows[i].game == (uint8_t)focus) {
                rl->cursor = (uint8_t)i;
            }
        }
    }
}

void port_rl_set_state(PortRomLoader *rl, int game, int state)
{
    if (rl == NULL || game < 1 || game > PORT_ROM_GAMES) { return; }
    rl->state[game] = (uint8_t)state;
}

PortRlAction port_rl_input(PortRomLoader *rl, PortRlInput in, int *game)
{
    const PortRlRow *r;
    unsigned n;
    if (game != NULL) { *game = 0; }
    if (rl == NULL || rl->nrows == 0u) { return PORT_RL_ACT_NONE; }
    switch (in) {
    case PORT_RL_IN_UP:
    case PORT_RL_IN_DOWN:
        for (n = 0u; n < rl->nrows; ++n) {                /* wrapping, over the gaps */
            rl->cursor = (uint8_t)((rl->cursor + (in == PORT_RL_IN_UP ? rl->nrows - 1u : 1u)) % rl->nrows);
            if (rl->rows[rl->cursor].kind != PORT_RL_ROW_GAP) { break; }
        }
        return PORT_RL_ACT_NONE;
    case PORT_RL_IN_BACK:
        return PORT_RL_ACT_BACK;
    case PORT_RL_IN_OK:
        r = &rl->rows[rl->cursor];
        switch (r->kind) {
        case PORT_RL_ROW_GAME:
            if (game != NULL) { *game = r->game; }
            return PORT_RL_ACT_LOAD;
        case PORT_RL_ROW_BROWSE: return PORT_RL_ACT_BROWSE;
        case PORT_RL_ROW_SCAN:   return PORT_RL_ACT_SCAN;
        case PORT_RL_ROW_PICK:   return PORT_RL_ACT_PICK;
        case PORT_RL_ROW_FORGET: return PORT_RL_ACT_FORGET;
        case PORT_RL_ROW_BACK:   return PORT_RL_ACT_BACK;
        default:                 return PORT_RL_ACT_NONE;
        }
    default:
        return PORT_RL_ACT_NONE;
    }
}

int port_rl_cursor_picks(const PortRomLoader *rl)
{
    uint8_t k;
    if (rl == NULL || rl->cursor >= rl->nrows) { return 0; }
    k = rl->rows[rl->cursor].kind;
    return k == PORT_RL_ROW_GAME || k == PORT_RL_ROW_BROWSE || k == PORT_RL_ROW_PICK;
}

void port_rl_row_text(const PortRomLoader *rl, unsigned row,
                      char *label, size_t label_len, char *value, size_t value_len)
{
    const PortRlRow *r;
    const char *l = "", *v = "";
    int web;
    if (label != NULL && label_len > 0u) { label[0] = '\0'; }
    if (value != NULL && value_len > 0u) { value[0] = '\0'; }
    if (rl == NULL || row >= rl->nrows) { return; }
    r = &rl->rows[row];
    web = (rl->flags & PORT_RL_WEB) != 0u;
    switch (r->kind) {
    case PORT_RL_ROW_GAME:
        l = port_rom_game_name(r->game);
        v = (rl->state[r->game] == PORT_RL_LOADED)  ? "LOADED"
          : (rl->state[r->game] == PORT_RL_PENDING) ? "READY AT GAME SELECT"
          :                                           "MISSING";
        break;
    case PORT_RL_ROW_BROWSE: l = "BROWSE FOR ROM FILES"; break;
    case PORT_RL_ROW_SCAN:   l = "SCAN A FOLDER FOR ROMS"; break;
    case PORT_RL_ROW_PICK:   l = "CHOOSE ROM FILES"; break;
    case PORT_RL_ROW_FORGET: l = web ? "FORGET THE ROMS STORED IN THIS BROWSER"
                                     : "FORGET THE SAVED ROM LOCATIONS"; break;
    case PORT_RL_ROW_BACK:   l = (rl->flags & PORT_RL_BOOT) ? "QUIT" : "BACK"; break;
    default: break;
    }
    if (label != NULL && label_len > 0u) { snprintf(label, label_len, "%s", l); }
    if (value != NULL && value_len > 0u) { snprintf(value, value_len, "%s", v); }
}

/* ── The file browser ─────────────────────────────────────────────────────── */

void port_fb_init(PortFileBrowser *fb, PortFbEntry *storage, unsigned cap)
{
    if (fb == NULL) { return; }
    memset(fb, 0, sizeof *fb);
    fb->entries = storage;
    fb->cap = (storage != NULL) ? cap : 0u;
}

static void fb_push(PortFileBrowser *fb, const char *name, int is_dir)
{
    if (fb->n >= fb->cap) { fb->truncated = 1u; return; }
    snprintf(fb->entries[fb->n].name, PORT_FB_NAME_MAX, "%s", name);
    fb->entries[fb->n].is_dir = (uint8_t)(is_dir != 0);
    fb->n++;
}

void port_fb_begin(PortFileBrowser *fb, int has_parent)
{
    if (fb == NULL) { return; }
    fb->n = 0u;
    fb->cursor = 0u;
    fb->top = 0u;
    fb->truncated = 0u;
    if (has_parent) { fb_push(fb, "..", 1); }
}

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

int port_fb_is_rom_name(const char *name)
{
    size_t n;
    if (name == NULL) { return 0; }
    n = strlen(name);
    return n > 4u && name[n - 4u] == '.' && lower(name[n - 3u]) == 'n' &&
           lower(name[n - 2u]) == 'e' && lower(name[n - 1u]) == 's';
}

int port_fb_add(PortFileBrowser *fb, const char *name, int is_dir)
{
    if (fb == NULL || name == NULL || name[0] == '\0') { return 0; }
    if (name[0] == '.') { return 0; }                  /* ".", "..", hidden */
    if (!is_dir && !port_fb_is_rom_name(name)) { return 0; }
    if (strlen(name) >= PORT_FB_NAME_MAX) { return 0; }
    if (fb->n >= fb->cap) { fb->truncated = 1u; return 0; }
    fb_push(fb, name, is_dir);
    return 1;
}

static int name_cmp(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        int d = lower((unsigned char)*a) - lower((unsigned char)*b);
        if (d != 0) { return d; }
        ++a; ++b;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/* "..", then the folders, then the files; each by name. */
static int entry_before(const PortFbEntry *a, const PortFbEntry *b)
{
    int ap = strcmp(a->name, "..") == 0, bp = strcmp(b->name, "..") == 0;
    if (ap != bp) { return ap; }
    if (a->is_dir != b->is_dir) { return a->is_dir; }
    return name_cmp(a->name, b->name) < 0;
}

void port_fb_end(PortFileBrowser *fb, const char *select)
{
    unsigned i, j;
    if (fb == NULL) { return; }
    for (i = 1u; i < fb->n; ++i) {                     /* insertion sort: a folder's worth */
        PortFbEntry t = fb->entries[i];
        j = i;
        while (j > 0u && entry_before(&t, &fb->entries[j - 1u])) {
            fb->entries[j] = fb->entries[j - 1u];
            --j;
        }
        fb->entries[j] = t;
    }
    fb->cursor = 0u;
    fb->top = 0u;
    if (select != NULL) {
        for (i = 0u; i < fb->n; ++i) {
            if (strcmp(fb->entries[i].name, select) == 0) { fb->cursor = i + 1u; break; }
        }
    }
}

unsigned port_fb_rows(const PortFileBrowser *fb)
{
    return (fb != NULL) ? fb->n + 1u : 0u;
}

static void fb_scroll(PortFileBrowser *fb, unsigned visible)
{
    if (visible == 0u) { visible = 1u; }
    if (fb->cursor < fb->top) { fb->top = fb->cursor; }
    if (fb->cursor >= fb->top + visible) { fb->top = fb->cursor - visible + 1u; }
}

PortFbAction port_fb_input(PortFileBrowser *fb, PortRlInput in, unsigned visible,
                           unsigned *index)
{
    unsigned rows, step;
    if (index != NULL) { *index = 0u; }
    if (fb == NULL) { return PORT_FB_NONE; }
    rows = port_fb_rows(fb);
    step = (visible > 1u) ? visible - 1u : 1u;
    switch (in) {
    case PORT_RL_IN_UP:
        fb->cursor = (fb->cursor + rows - 1u) % rows;
        break;
    case PORT_RL_IN_DOWN:
        fb->cursor = (fb->cursor + 1u) % rows;
        break;
    case PORT_RL_IN_PAGE_UP:
        fb->cursor = (fb->cursor > step) ? fb->cursor - step : 0u;
        break;
    case PORT_RL_IN_PAGE_DOWN:
        fb->cursor = (fb->cursor + step < rows) ? fb->cursor + step : rows - 1u;
        break;
    case PORT_RL_IN_LEFT:
        return PORT_FB_UP;
    case PORT_RL_IN_BACK:
        return PORT_FB_CANCEL;
    case PORT_RL_IN_RIGHT:
    case PORT_RL_IN_OK:
        if (fb->cursor == 0u) { return (in == PORT_RL_IN_OK) ? PORT_FB_SCAN : PORT_FB_NONE; }
        if (index != NULL) { *index = fb->cursor - 1u; }
        if (strcmp(fb->entries[fb->cursor - 1u].name, "..") == 0) { return PORT_FB_UP; }
        return fb->entries[fb->cursor - 1u].is_dir ? PORT_FB_OPEN_DIR
             : (in == PORT_RL_IN_OK) ? PORT_FB_OPEN_FILE : PORT_FB_NONE;
    default:
        break;
    }
    fb_scroll(fb, visible);
    return PORT_FB_NONE;
}

void port_fb_row_text(const PortFileBrowser *fb, unsigned row, char *out, size_t len)
{
    const PortFbEntry *e;
    if (out == NULL || len == 0u) { return; }
    out[0] = '\0';
    if (fb == NULL || row >= port_fb_rows(fb)) { return; }
    if (row == 0u) { snprintf(out, len, "[ LOAD EVERY ROM IN THIS FOLDER ]"); return; }
    e = &fb->entries[row - 1u];
    snprintf(out, len, "%s%s", e->name, e->is_dir ? "/" : "");
}
