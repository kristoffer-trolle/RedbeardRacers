/* Tiny 5x7 bitmap font (own design, public domain), uppercase + digits + a few
 * symbols + Danish Æ Ø Å. Baked into one 128x64 texture at startup; text is
 * drawn as textured quads through the renderer's 2D API.
 * 21-12-2026 (three languages): Chinese characters come from a second sheet of 12x12 glyphs (font_cjk_load: only the
 * characters the Chinese translation uses, tools/lang_font.py; the language menu's own few are baked in, font_menu.h). */
#include <string.h>

#include "render.h"
#ifdef BRW_GFX
#include "gfx.h"
#endif
#include "font_menu.h"

/* each glyph: 7 rows, low 5 bits used, MSB of the 5 = leftmost pixel */
typedef struct { char c; u8 rows[7]; } Glyph;

static const Glyph g_glyphs[] = {
    {' ', {0, 0, 0, 0, 0, 0, 0}},
    {'!', {4, 4, 4, 4, 4, 0, 4}},
    {'"', {10, 10, 0, 0, 0, 0, 0}},
    {'#', {10, 31, 10, 10, 10, 31, 10}},
    {'%', {25, 26, 2, 4, 8, 11, 19}},
    {'\'', {4, 4, 0, 0, 0, 0, 0}},
    {'(', {2, 4, 8, 8, 8, 4, 2}},
    {')', {8, 4, 2, 2, 2, 4, 8}},
    {'*', {0, 21, 14, 31, 14, 21, 0}},
    {'+', {0, 4, 4, 31, 4, 4, 0}},
    {',', {0, 0, 0, 0, 6, 4, 8}},
    {'-', {0, 0, 0, 31, 0, 0, 0}},
    {'.', {0, 0, 0, 0, 0, 12, 12}},
    {'/', {1, 1, 2, 4, 8, 16, 16}},
    {'0', {14, 17, 19, 21, 25, 17, 14}},
    {'1', {4, 12, 4, 4, 4, 4, 14}},
    {'2', {14, 17, 1, 2, 4, 8, 31}},
    {'3', {31, 2, 4, 2, 1, 17, 14}},
    {'4', {2, 6, 10, 18, 31, 2, 2}},
    {'5', {31, 16, 30, 1, 1, 17, 14}},
    {'6', {6, 8, 16, 30, 17, 17, 14}},
    {'7', {31, 1, 2, 4, 8, 8, 8}},
    {'8', {14, 17, 17, 14, 17, 17, 14}},
    {'9', {14, 17, 17, 15, 1, 2, 12}},
    {':', {0, 12, 12, 0, 12, 12, 0}},
    {';', {0, 12, 12, 0, 12, 4, 8}},
    {'<', {2, 4, 8, 16, 8, 4, 2}},
    {'=', {0, 0, 31, 0, 31, 0, 0}},
    {'>', {8, 4, 2, 1, 2, 4, 8}},
    {'?', {14, 17, 1, 2, 4, 0, 4}},
    {'A', {14, 17, 17, 31, 17, 17, 17}},
    {'B', {30, 17, 17, 30, 17, 17, 30}},
    {'C', {14, 17, 16, 16, 16, 17, 14}},
    {'D', {28, 18, 17, 17, 17, 18, 28}},
    {'E', {31, 16, 16, 30, 16, 16, 31}},
    {'F', {31, 16, 16, 30, 16, 16, 16}},
    {'G', {14, 17, 16, 23, 17, 17, 15}},
    {'H', {17, 17, 17, 31, 17, 17, 17}},
    {'I', {14, 4, 4, 4, 4, 4, 14}},
    {'J', {7, 2, 2, 2, 2, 18, 12}},
    {'K', {17, 18, 20, 24, 20, 18, 17}},
    {'L', {16, 16, 16, 16, 16, 16, 31}},
    {'M', {17, 27, 21, 21, 17, 17, 17}},
    {'N', {17, 17, 25, 21, 19, 17, 17}},
    {'O', {14, 17, 17, 17, 17, 17, 14}},
    {'P', {30, 17, 17, 30, 16, 16, 16}},
    {'Q', {14, 17, 17, 17, 21, 18, 13}},
    {'R', {30, 17, 17, 30, 20, 18, 17}},
    {'S', {15, 16, 16, 14, 1, 1, 30}},
    {'T', {31, 4, 4, 4, 4, 4, 4}},
    {'U', {17, 17, 17, 17, 17, 17, 14}},
    {'V', {17, 17, 17, 17, 17, 10, 4}},
    {'W', {17, 17, 17, 21, 21, 21, 10}},
    {'X', {17, 17, 10, 4, 10, 17, 17}},
    {'Y', {17, 17, 10, 4, 4, 4, 4}},
    {'Z', {31, 1, 2, 4, 8, 16, 31}},
    {'\x01', {15, 20, 20, 31, 20, 20, 23}}, /* Æ */
    {'\x02', {13, 18, 21, 21, 21, 9, 22}},  /* Ø */
    {'\x03', {4, 0, 14, 17, 31, 17, 17}},   /* Å */
};

#define CELL_W 8
#define CELL_H 8
#define TEX_W 128
#define TEX_H 64

static u32 g_font_tex;
static void cjk_menu_glyphs(void);
static u8 g_slot[256]; /* char -> glyph index + 1 */

void font_init(void) {
    static u8 rgba[TEX_W * TEX_H * 4];
    memset(rgba, 0, sizeof rgba);
    for (int i = 0; i < ARRAY_LEN(g_glyphs); i++) {
        int gx = (i % (TEX_W / CELL_W)) * CELL_W, gy = (i / (TEX_W / CELL_W)) * CELL_H;
        for (int r = 0; r < 7; r++)
            for (int c = 0; c < 5; c++)
                if (g_glyphs[i].rows[r] & (16 >> c)) {
                    u8 *p = rgba + ((gy + r) * TEX_W + gx + c) * 4;
                    p[0] = p[1] = p[2] = p[3] = 255;
                }
        g_slot[(u8)g_glyphs[i].c] = (u8)(i + 1);
    }
    g_font_tex = r_texture_create_rgba(TEX_W, TEX_H, rgba);
#ifdef BRW_GFX
    gfx_texture_ui(g_font_tex);
#endif
    cjk_menu_glyphs();
}

/* the Chinese glyph sheet: sorted codepoints, cell k at (k % cols, k / cols) of a g_cjk_w x g_cjk_h texture */
#define CJK_CELL 12
#define CJK_MAX 1764 /* (42 x 42 cells: a 512 x 512 sheet) */
static u32 g_cjk_cp[CJK_MAX];
static int g_cjk_n, g_cjk_w, g_cjk_h, g_cjk_cols;
static u32 g_cjk_tex;

static int cjk_find(u32 cp) {
    int lo = 0, hi = g_cjk_n - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (g_cjk_cp[m] == cp) return m;
        if (g_cjk_cp[m] < cp) lo = m + 1;
        else hi = m - 1;
    }
    return -1;
}

/* "BRF1" u16 n, u16 cell, n x {u32 cp, u16 rows[cell]} little endian (read byte by byte: the same file on every target).
 * scratch: room for the sheet's RGBA pixels while the texture is made (font_cjk_bytes; the caller's - an arena's top);
 * the texture's own memory is the backend's, like the Latin sheet's. 1 = ok */
size_t font_cjk_bytes(int n) {
    int w = 32, h = 16;
    while (w < 512 && (w / CJK_CELL) * (w / CJK_CELL) < n) w *= 2;
    while (h < (n + w / CJK_CELL - 1) / (w / CJK_CELL) * CJK_CELL) h *= 2;
    return (size_t)w * h * 4;
}
int font_cjk_load(const u8 *b, int len, u8 *scratch, size_t scratch_size) {
    if (len < 8 || memcmp(b, "BRF1", 4) || (b[6] | b[7] << 8) != CJK_CELL) return 0;
    int n = b[4] | b[5] << 8;
    if (n > CJK_MAX) n = CJK_MAX;
    int rec = 4 + 2 * CJK_CELL, w = 32, h = 16;
    while (w < 512 && (w / CJK_CELL) * (w / CJK_CELL) < n) w *= 2;
    int cols = w / CJK_CELL;
    while (h < (n + cols - 1) / cols * CJK_CELL) h *= 2;
    if (8 + n * rec > len || h > 512 || (size_t)w * h * 4 > scratch_size) return 0;
    memset(scratch, 0, (size_t)w * h * 4);
    for (int k = 0; k < n; k++) {
        const u8 *g = b + 8 + k * rec;
        g_cjk_cp[k] = (u32)g[0] | (u32)g[1] << 8 | (u32)g[2] << 16 | (u32)g[3] << 24;
        int gx = (k % cols) * CJK_CELL, gy = (k / cols) * CJK_CELL;
        for (int r = 0; r < CJK_CELL; r++) {
            u16 row = (u16)(g[4 + 2 * r] | g[5 + 2 * r] << 8);
            for (int c = 0; c < CJK_CELL; c++)
                if (row & (0x8000 >> c)) {
                    u8 *p = scratch + ((gy + r) * w + gx + c) * 4;
                    p[0] = p[1] = p[2] = p[3] = 255;
                }
        }
    }
    g_cjk_n = n, g_cjk_w = w, g_cjk_h = h, g_cjk_cols = cols;
    g_cjk_tex = r_texture_create_rgba(w, h, scratch);
#ifdef BRW_GFX
    gfx_texture_ui(g_cjk_tex);
#endif
    return g_cjk_tex != 0;
}

static void cjk_menu_glyphs(void) { /* the language menu's "中文" - before any file is read */
    u8 b[8 + ARRAY_LEN(k_menu_glyphs) * (4 + 2 * CJK_CELL)], *q = b + 8;
    memcpy(b, "BRF1", 4);
    b[4] = (u8)ARRAY_LEN(k_menu_glyphs), b[5] = 0, b[6] = CJK_CELL, b[7] = 0;
    for (int i = 0; i < ARRAY_LEN(k_menu_glyphs); i++) {
        u32 cp = k_menu_glyphs[i].cp;
        q[0] = (u8)cp, q[1] = (u8)(cp >> 8), q[2] = (u8)(cp >> 16), q[3] = (u8)(cp >> 24), q += 4;
        for (int r = 0; r < CJK_CELL; r++) q[0] = (u8)k_menu_glyphs[i].rows[r], q[1] = (u8)(k_menu_glyphs[i].rows[r] >> 8), q += 2;
    }
    static u8 px[32 * 16 * 4]; /* (2 glyphs: a 32 x 16 sheet) */
    font_cjk_load(b, (int)sizeof b, px, sizeof px);
}

/* the next character as a codepoint (UTF-8). The Latin sheet: æøåÆØÅ -> 1..3, lowercase drawn as uppercase */
static u32 next_char(const char **s) {
    const u8 *p = (const u8 *)*s;
    u32 c = *p++;
    if (c >= 0xC0) {
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        c &= 0x3F >> more;
        while (more-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
    }
    if (c == 0xC6 || c == 0xE6) c = 1;
    else if (c == 0xD8 || c == 0xF8) c = 2;
    else if (c == 0xC5 || c == 0xE5) c = 3;
    else if (c >= 'a' && c <= 'z') c -= 32;
    else if (c >= 0xFF01 && c <= 0xFF5E) c = c - 0xFF01 + '!'; /* (full-width punctuation in Chinese text: ！，：？ ...) */
    else if (c == 0x3002) c = '.';                               /* (。) */
    else if (c == 0x3001) c = ',';                               /* (、) */
    *s = (const char *)p;
    return c;
}

#define CJK_W 10.0f /* a Chinese character's advance (font units: a Latin one is 6) - drawn 9 units big, a little above the line */

void font_glyph_rows(char c, u8 rows[7]) { /* (lang.c: a Latin letter in a Chinese sign) */
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    memset(rows, 0, 7);
    for (size_t i = 0; i < sizeof g_glyphs / sizeof g_glyphs[0]; i++)
        if (g_glyphs[i].c == c) { memcpy(rows, g_glyphs[i].rows, 7); return; }
}

extern const char *(*g_font_tr)(const char *); /* the language's translation (lang.c; NULL: none) - every text drawn goes through it */
f32 font_width(const char *s, f32 scale) {
    if (g_font_tr) s = g_font_tr(s);
    f32 n = 0;
    while (*s) {
        u32 c = next_char(&s);
        n += c >= 0x2E80 ? CJK_W : 6;
    }
    return n * scale;
}

void font_draw(const char *s, f32 x, f32 y, f32 scale, u32 rgba) {
    if (g_font_tr) s = g_font_tr(s);
    f32 cx = x;
    while (*s) {
        u32 c = next_char(&s);
        if (c == '\n') {
            cx = x;
            y += 9 * scale;
            continue;
        }
        if (c >= 0x2E80) { /* Chinese */
            int k = cjk_find(c);
            if (k >= 0 && g_cjk_tex) {
                f32 u0 = (f32)((k % g_cjk_cols) * CJK_CELL) / g_cjk_w, v0 = (f32)((k / g_cjk_cols) * CJK_CELL) / g_cjk_h;
                const f32 eu = 0.03f / g_cjk_w, ev = 0.03f / g_cjk_h;
                r_quad2d(cx, y - 1.5f * scale, 9 * scale, 9 * scale, g_cjk_tex, u0 + eu, v0 + ev,
                         u0 + (f32)CJK_CELL / g_cjk_w - eu, v0 + (f32)CJK_CELL / g_cjk_h - ev, rgba);
            }
            cx += CJK_W * scale;
            continue;
        }
        int gi = c < 256 && g_slot[c] ? g_slot[c] - 1 : g_slot[(u8)'?'] - 1;
        if (c != ' ') {
            f32 u0 = (f32)((gi % (TEX_W / CELL_W)) * CELL_W) / TEX_W, v0 = (f32)((gi / (TEX_W / CELL_W)) * CELL_H) / TEX_H;
            const f32 eu = 0.03f / TEX_W, ev = 0.03f / TEX_H; /* (round 62: a hair inside the glyph - a real 3DS sampled the neighbour's edge) */
            r_quad2d(cx, y, 5 * scale, 7 * scale, g_font_tex, u0 + eu, v0 + ev, u0 + 5.0f / TEX_W - eu, v0 + 7.0f / TEX_H - ev, rgba);
        }
        cx += 6 * scale;
    }
}

/* text with a 1px dark shadow, readable on any background */
void font_draw_shadow(const char *s, f32 x, f32 y, f32 scale, u32 rgba) {
    font_draw(s, x + scale, y + scale, scale, 0x000000c0);
    font_draw(s, x, y, scale, rgba);
}
