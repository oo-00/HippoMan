/* sdl_ui_font.h -- the port's own 3x5 menu font and the few primitives that
 * draw it into a 256x240 RGBA frame: the settings menu (sdl_main.c) and the
 * LOAD ROMS screen (sdl_rom_loader.c).  Port-owned, not ROM content, so a
 * screen drawn with it needs no ROM at all. */
#ifndef SDL_UI_FONT_H
#define SDL_UI_FONT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define UI_FB_W 256            /* the frame the primitives draw into */
#define UI_FB_H 240

/* 3x5 uppercase font: 5 rows of 3 bits, MSB = leftmost pixel. */
static const uint8_t k_ui_font[][5] = {
    /* space */ {0,0,0,0,0},
    /* A */ {2,5,7,5,5}, /* B */ {6,5,6,5,6}, /* C */ {3,4,4,4,3},
    /* D */ {6,5,5,5,6}, /* E */ {7,4,6,4,7}, /* F */ {7,4,6,4,4},
    /* G */ {3,4,5,5,3}, /* H */ {5,5,7,5,5}, /* I */ {7,2,2,2,7},
    /* J */ {1,1,1,5,2}, /* K */ {5,5,6,5,5}, /* L */ {4,4,4,4,7},
    /* M */ {5,7,7,5,5}, /* N */ {5,7,7,7,5}, /* O */ {2,5,5,5,2},
    /* P */ {6,5,6,4,4}, /* Q */ {2,5,5,7,3}, /* R */ {6,5,6,5,5},
    /* S */ {3,4,2,1,6}, /* T */ {7,2,2,2,2}, /* U */ {5,5,5,5,7},
    /* V */ {5,5,5,5,2}, /* W */ {5,5,7,7,5}, /* X */ {5,5,2,5,5},
    /* Y */ {5,5,2,2,2}, /* Z */ {7,1,2,4,7},
    /* 0 */ {7,5,5,5,7}, /* 1 */ {2,6,2,2,7}, /* 2 */ {7,1,7,4,7},
    /* 3 */ {7,1,7,1,7}, /* 4 */ {5,5,7,1,1}, /* 5 */ {7,4,7,1,7},
    /* 6 */ {7,4,7,5,7}, /* 7 */ {7,1,2,2,2}, /* 8 */ {7,5,7,5,7},
    /* 9 */ {7,5,7,1,7},
    /* -  */ {0,0,7,0,0}, /* +  */ {0,2,7,2,0}, /* :  */ {0,2,0,2,0},
    /* /  */ {1,1,2,4,4}, /* .  */ {0,0,0,0,2}, /* <  */ {1,2,4,2,1},
    /* >  */ {4,2,1,2,4}, /* %  */ {5,1,2,4,5}, /* ?  */ {6,1,2,0,2},
    /* !  */ {2,2,2,0,2}, /* =  */ {0,7,0,7,0}, /* ,  */ {0,0,0,2,4},
    /* ;  */ {0,2,0,2,4}, /* '  */ {2,2,0,0,0}, /* [  */ {3,2,2,2,3},
    /* ]  */ {6,2,2,2,6}, /* (  */ {1,2,2,2,1}, /* )  */ {4,2,2,2,4},
    /* \  */ {4,4,2,1,1}, /* *  */ {0,5,2,5,0}, /* #  */ {5,7,5,7,5},
    /* &  */ {2,5,2,5,3}, /* @  */ {2,5,7,4,3}, /* $  */ {3,6,3,3,6},
    /* _  */ {0,0,0,0,7}, /* "  */ {5,5,0,0,0},
    /* fallback box for anything with no glyph */ {7,5,5,5,7}
};

/* Map a character to its k_ui_font row; anything unknown renders as space. */
static inline int ui_glyph(char ch)
{
    /* Covers every printable character SDL_GetScancodeName can return, so a key
     * bound to a punctuation key shows its real name instead of a blank. */
    static const char *k_punct = "-+:/.<>%?!=,;'[]()\\*#&@$_\"";
    const char *p;

    if (ch >= 'a' && ch <= 'z') { ch = (char)(ch - 32); }
    if (ch == ' ')              { return 0; }
    if (ch >= 'A' && ch <= 'Z') { return 1 + (ch - 'A'); }
    if (ch >= '0' && ch <= '9') { return 27 + (ch - '0'); }
    p = strchr(k_punct, ch);
    if (p != NULL)              { return 37 + (int)(p - k_punct); }
    /* Last entry: a box, so an unrenderable name is still visibly BOUND. */
    return (int)(sizeof(k_ui_font) / sizeof(k_ui_font[0])) - 1;
}

#define UI_GLYPH_W 3
#define UI_GLYPH_H 5
#define UI_ADVANCE 4          /* glyph + 1px gap */
#define UI_ROW_H   7

static inline void ui_pixel(uint8_t *rgba, int x, int y, uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t *p;
    if (x < 0 || y < 0 || x >= UI_FB_W || y >= UI_FB_H) { return; }
    p = rgba + ((size_t)y * UI_FB_W + x) * 4u;
    p[0] = r; p[1] = g; p[2] = b; p[3] = 255u;
}

static inline void ui_fill(uint8_t *rgba, int x, int y, int w, int h,
                    uint8_t r, uint8_t g, uint8_t b)
{
    int px, py;
    for (py = y; py < y + h; py++) {
        for (px = x; px < x + w; px++) { ui_pixel(rgba, px, py, r, g, b); }
    }
}

static inline int ui_text(uint8_t *rgba, int x, int y, const char *s,
                   uint8_t r, uint8_t g, uint8_t b)
{
    int row, col;
    for (; *s != '\0'; s++) {
        const uint8_t *gl = k_ui_font[ui_glyph(*s)];
        for (row = 0; row < UI_GLYPH_H; row++) {
            for (col = 0; col < UI_GLYPH_W; col++) {
                if (gl[row] & (1u << (UI_GLYPH_W - 1 - col))) {
                    ui_pixel(rgba, x + col, y + row, r, g, b);
                }
            }
        }
        x += UI_ADVANCE;
    }
    return x;
}

#endif /* SDL_UI_FONT_H */
