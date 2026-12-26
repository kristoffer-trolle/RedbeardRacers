/* The three languages (lang.h). */
#include "lang.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/version.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#if !defined(GEKKO) && !defined(__3DS__)
#include <SDL2/SDL.h>
#endif

int g_lang = LANG_DA;
static const char *const k_code[LANG_COUNT] = {"da", "en", "zh"};
const char *lang_code(void) { return k_code[g_lang]; }

/* ---------------------------------------------------------------- the choice, remembered */
static const char *choice_path(void) {
#ifdef GEKKO
    return "sd:/apps/brw/lang.txt";
#elif defined(__3DS__)
    return "sdmc:/3ds/brw/lang.txt";
#else
    static char path[512];
    if (!path[0]) {
        char *base = SDL_GetBasePath();
        snprintf(path, sizeof path, "%sbrw_lang.txt", base ? base : "");
        if (base) SDL_free(base);
    }
    return path;
#endif
}
static int code_index(const char *s) {
    for (int i = 0; s && i < LANG_COUNT; i++)
        if (!strncmp(s, k_code[i], 2)) return i;
    return -1;
}

/* ---------------------------------------------------------------- the menu */
/* the flags, drawn (nothing to load): Denmark, England (St George's cross - the English language), China (five yellow stars) */
static void rect(f32 x, f32 y, f32 w, f32 h, u32 rgba) { r_quad2d(x, y, w, h, 0, 0, 0, 0, 0, rgba); }
static void star(f32 cx, f32 cy, f32 r, u32 rgba) { /* a little pixel star, 5 x 5 cells */
    static const char *k[5] = {"..#..", "..#..", "#####", ".###.", ".#.#."};
    f32 c = 2.0f * r / 5.0f;
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 5; x++)
            if (k[y][x] == '#') rect(cx - r + x * c, cy - r + y * c, c + 0.5f, c + 0.5f, rgba);
}
static void flag(int lang, f32 x, f32 y, f32 w, f32 h) {
    rect(x - 2, y - 2, w + 4, h + 4, 0x000000ff);
    if (lang == LANG_DA) {
        rect(x, y, w, h, 0xc8102eff);
        rect(x + w * 12.0f / 37.0f, y, w * 4.0f / 37.0f, h, 0xffffffff);
        rect(x, y + h * 12.0f / 28.0f, w, h * 4.0f / 28.0f, 0xffffffff);
    } else if (lang == LANG_EN) {
        rect(x, y, w, h, 0xffffffff);
        rect(x + w * 0.44f, y, w * 0.12f, h, 0xce1124ff);
        rect(x, y + h * 0.40f, w, h * 0.20f, 0xce1124ff);
    } else {
        rect(x, y, w, h, 0xde2910ff);
        star(x + w * 0.17f, y + h * 0.27f, h * 0.16f, 0xffde00ff);
        star(x + w * 0.33f, y + h * 0.10f, h * 0.06f, 0xffde00ff);
        star(x + w * 0.40f, y + h * 0.21f, h * 0.06f, 0xffde00ff);
        star(x + w * 0.40f, y + h * 0.36f, h * 0.06f, 0xffde00ff);
        star(x + w * 0.33f, y + h * 0.47f, h * 0.06f, 0xffde00ff);
    }
}

static const char *const k_name[LANG_COUNT] = {"DANSK", "ENGLISH", "中文"};

#ifdef BRW_N3DS
/* the New 3DS with the 3D slider up: the menu floats over a deep shaft - square rings, one inside the other, each further down and
 * darker, sinking slowly */
static void shaft(int sw, int sh, double t) {
    enum { N = 22 };
    f32 on = CLAMP(r_stereo() * 4.0f, 0.0f, 1.0f), move = (f32)fmod(t * 0.35, 2.0); /* (2 rings: the colours take turns) */
    for (int k = 0; k < N; k++) {
        f32 d = 1.0f + MAX(0.0f, ((f32)k - move) * 0.17f); /* how far down, 1 = in the screen */
        f32 w = (f32)sw / d, h = (f32)sh / d, l = 1.0f / (1.0f + (d - 1.0f) * 0.55f);
        u32 r = (u32)((k & 1 ? 52 : 26) * l), g = (u32)((k & 1 ? 78 : 44) * l), b = (u32)((k & 1 ? 138 : 86) * l);
        r_2d_depth(-11.0f * (1.0f - 1.0f / d));
        rect((sw - w) * 0.5f, (sh - h) * 0.5f, w, h, r << 24 | g << 16 | b << 8 | (u32)(on * 255.0f));
    }
}
#endif

static void menu_draw(int sel, double t, int swap) {
    int sw, sh;
    plat_size(&sw, &sh);
    Mat4 id = m4_identity();
    r_frame_begin(&id, &id, 0x101830, 1e6f, 2e6f);
    r_begin_2d(sw, sh);
#ifdef BRW_N3DS
    if (r_stereo() > 0.0f) shaft(sw, sh, t);
#endif
    f32 u = (f32)sh / 240.0f; /* (the 3DS's top screen is 240 high: the layout's unit) */
    f32 fw = 42 * u, fh = 28 * u, gap = 18 * u, top = (sh - 3 * fh - 2 * gap) * 0.5f;
    f32 ts = 3.0f * u, tw = 0;
    for (int i = 0; i < LANG_COUNT; i++) tw = fmaxf(tw, font_width(k_name[i], ts));
    f32 x0 = (sw - (fw + 14 * u + tw)) * 0.5f;
    for (int i = 0; i < LANG_COUNT; i++) {
        f32 y = top + i * (fh + gap);
#ifdef BRW_N3DS
        r_2d_depth(i == sel ? 3.0f : 0.0f); /* (the chosen row comes out of the screen) */
#endif
        if (i == sel) { /* the chosen row: a yellow frame, and an arrow that bobs */
            f32 m = 6 * u, b = 2 * u;
            u32 c = 0xffd23cff;
            rect(x0 - m, y - m, fw + 14 * u + tw + 2 * m, b, c);
            rect(x0 - m, y + fh + m - b, fw + 14 * u + tw + 2 * m, b, c);
            rect(x0 - m, y - m, b, fh + 2 * m, c);
            rect(x0 + fw + 14 * u + tw + m - b, y - m, b, fh + 2 * m, c);
            f32 bob = 3 * u * sinf((f32)t * 6.0f);
            font_draw_shadow(">", x0 - 22 * u + bob, y + fh * 0.5f - 3.5f * ts * 0.8f, ts * 0.8f, c);
        }
        flag(i, x0, y, fw, fh);
        font_draw_shadow(k_name[i], x0 + fw + 14 * u, y + fh * 0.5f - 3.5f * ts, ts, i == sel ? 0xffffffff : 0xb4bed2ff);
    }
    font_draw("V" BRW_VERSION, 6 * u, sh - 12 * u, u, 0x5a6b94ff);
    r_end_2d();
    r_frame_end();
    if (swap) plat_swap();
}

void lang_choose(void) {
    const char *shot = plat_getenv("BRW_LANGMENU_SHOT"); /* test: the menu (row BRW_LANGMENU_SEL) as a picture, then quit */
    if (shot) {
        const char *ss = plat_getenv("BRW_LANGMENU_SEL");
        int sw, sh;
        plat_size(&sw, &sh);
        for (int i = 0; i < 3; i++) menu_draw(ss ? atoi(ss) : 0, 0.1, 1);
        menu_draw(ss ? atoi(ss) : 0, 0.1, 0);
        r_screenshot(shot, sw, sh);
#ifdef __3DS__
        plat_swap(); /* (the 3DS takes the picture when the frame is handed over) */
#endif
        LOG("language menu shot: %s", shot);
        exit(0);
    }
    const char *e = plat_getenv("BRW_LANG");
    int k = code_index(e);
    const char *autop = plat_getenv("BRW_LANGMENU_AUTO"); /* test: the menu runs this many frames, then takes row BRW_LANGMENU_SEL */
    if (k >= 0 || (plat_getenv("BRW_SHOT") && !autop)) { /* (a test run: Danish unless BRW_LANG says otherwise) */
        g_lang = k >= 0 ? k : LANG_DA;
        LOG("language: %s (%s)", k_code[g_lang], k >= 0 ? "BRW_LANG" : "test run");
        return;
    }
    int sel = LANG_DA;
    char buf[8] = {0};
    FILE *f = fopen(choice_path(), "rb");
    if (f) {
        if (fread(buf, 1, sizeof buf - 1, f) > 0 && code_index(buf) >= 0) sel = code_index(buf);
        fclose(f);
    }
    Input in;
    memset(&in, 0, sizeof in); /* (plat_poll only sets quit: left uninitialised, stack garbage closed the game at the menu) */
    double t0 = plat_time();
    int frames_left = autop ? atoi(autop) : 0;
    int held = 1, last_dir = 0; /* (a button still down from the system menu that started us must be let go first) */
    for (;;) {
        plat_poll(&in);
        if (in.quit) exit(0);
        if (!(in.held & (BTN_A | BTN_START | BTN_X))) held = 0;
        int dir = (in.pressed & BTN_UP) || in.ly > 0.5f ? -1 : (in.pressed & BTN_DOWN) || in.ly < -0.5f ? 1 : 0;
        if (dir && dir != last_dir) sel = (sel + dir + LANG_COUNT) % LANG_COUNT;
        last_dir = (in.pressed & (BTN_UP | BTN_DOWN)) ? 0 : dir;
        if (!held && (in.pressed & (BTN_A | BTN_START | BTN_X))) break;
        if (autop && --frames_left < 0) {
            const char *ss = plat_getenv("BRW_LANGMENU_SEL");
            sel = ss ? atoi(ss) % LANG_COUNT : sel;
            break;
        }
        menu_draw(sel, plat_time() - t0, 1);
    }
    g_lang = sel;
    f = fopen(choice_path(), "wb");
    if (f) {
        fputs(k_code[g_lang], f);
        fclose(f);
    }
    LOG("language: %s (chosen)", k_code[g_lang]);
}

/* ---------------------------------------------------------------- the texts */
/* one table: FNV-1a of the English text -> its translation; the file's own bytes hold the strings (tabs/newlines -> 0) */
#define TR_BITS 12
#define TR_SIZE (1 << TR_BITS)
/* the world's signs in Chinese are drawn from the glyphs (lang_sign_tex) */
static const u8 *g_glyphs; /* zh_font.bin: 'BRF1', u16 count, u16 cell (12), count x {u32 codepoint, u16 rows[12]} (little endian) */
static int g_nglyphs;
const char *(*g_font_tr)(const char *); /* (font.c reads it: every text drawn goes through it) */
static const char **g_tr_key, **g_tr_val; /* (TR_SIZE each, in the arena; NULL: no translation - English) */

static u32 fnv(const char *s) {
    u32 h = 2166136261u;
    while (*s) h = (h ^ (u8)*s++) * 16777619u;
    return h;
}

static void unescape(char *s) { /* \n and \t in the file -> the characters */
    char *o = s;
    for (; *s; s++) {
        if (s[0] == '\\' && (s[1] == 'n' || s[1] == 't' || s[1] == '\\')) {
            *o++ = s[1] == 'n' ? '\n' : s[1] == 't' ? '\t' : '\\';
            s++;
        } else {
            *o++ = *s;
        }
    }
    *o = 0;
}

void lang_load(Arena *a, const char *root) {
    snprintf(g_snd_lang, sizeof g_snd_lang, "%s", k_code[g_lang]); /* (the spoken files: "_<code>" - audio.h) */
    char path[512]; /* (English: only en.txt - the keys with a "@context", e.g. "BLACK@legs" -> "BLACK") */
    snprintf(path, sizeof path, "%s/lang/%s.txt", root, k_code[g_lang]);
    size_t n = 0;
    char *txt = arena_load_file(a, path, &n);
    char *end = txt ? arena_alloc(a, 1, 1) : NULL; /* (the terminator, right after the file) */
    g_tr_key = arena_alloc(a, sizeof *g_tr_key * TR_SIZE, 4);
    g_tr_val = arena_alloc(a, sizeof *g_tr_val * TR_SIZE, 4);
    if (!txt || !end || !g_tr_key || !g_tr_val) {
        LOG("language %s: no %s - English texts", k_code[g_lang], path);
        g_tr_key = g_tr_val = NULL;
        return;
    }
    memset(g_tr_key, 0, sizeof *g_tr_key * TR_SIZE);
    memset(g_tr_val, 0, sizeof *g_tr_val * TR_SIZE);
    txt[n] = 0; /* (end == txt + n when the file's size was aligned; either way the byte after it is ours) */
    int count = 0, full = 0;
    for (char *l = txt; l && *l;) {
        char *nl = strchr(l, '\n'), *tab = strchr(l, '\t');
        if (nl) *nl = 0;
        if (nl && nl > l && nl[-1] == '\r') nl[-1] = 0;
        if (*l != '#' && tab && (!nl || tab < nl)) {
            *tab = 0;
            unescape(l);
            unescape(tab + 1);
            u32 h = fnv(l) & (TR_SIZE - 1);
            int probe = 0;
            while (g_tr_key[h] && probe < TR_SIZE) h = (h + 1) & (TR_SIZE - 1), probe++;
            if (probe < TR_SIZE && count < TR_SIZE * 3 / 4) g_tr_key[h] = l, g_tr_val[h] = tab + 1, count++;
            else full = 1;
        }
        l = nl ? nl + 1 : NULL;
    }
    LOG("language %s: %d texts%s", k_code[g_lang], count, full ? " - TABLE FULL (raise TR_BITS)" : "");
    g_font_tr = lang_tr; /* (every text drawn goes through it - font.c, icons.c, keys.c) */
    if (g_lang == LANG_ZH) { /* the Chinese glyphs (only those the translation uses) */
        snprintf(path, sizeof path, "%s/lang/zh_font.bin", root);
        size_t mark = arena_mark(a), fn = 0;
        u8 *fb = arena_load_file(a, path, &fn);
        int glyphs = fb && fn >= 8 ? fb[4] | fb[5] << 8 : 0;
        size_t need = font_cjk_bytes(glyphs);
        u8 *scratch = glyphs ? arena_alloc(a, need, 32) : NULL;
        int ok = scratch && font_cjk_load(fb, (int)fn, scratch, need);
        LOG("language zh: %d glyphs (%s, %u KB sheet)", glyphs, ok ? "ok" : "FAILED", (unsigned)(need >> 10));
        arena_reset_to(a, mark); /* (the texture has its own copy) */
        g_glyphs = arena_load_file(a, path, &fn); /* (kept: the signs in the world are drawn from it - lang_sign_tex; ~13 KB) */
        g_nglyphs = g_glyphs && fn >= 8 ? g_glyphs[4] | g_glyphs[5] << 8 : 0;
    }
}

const char *lang_tr(const char *en) {
    if (!en || !g_tr_key) return en;
    u32 h = fnv(en) & (TR_SIZE - 1);
    for (int probe = 0; g_tr_key[h] && probe < TR_SIZE; probe++, h = (h + 1) & (TR_SIZE - 1))
        if (!strcmp(g_tr_key[h], en)) return g_tr_val[h];
    return en;
}

/* ---- the world's signs in Chinese ---- */
#define GLYPH_REC 28

static u32 utf8_next(const char **s) {
    const u8 *p = (const u8 *)*s;
    u32 c = *p++;
    if (c >= 0xF0 && p[0] && p[1] && p[2]) c = (c & 7) << 18 | (p[0] & 63u) << 12 | (p[1] & 63u) << 6 | (p[2] & 63u), p += 3;
    else if (c >= 0xE0 && p[0] && p[1]) c = (c & 15) << 12 | (p[0] & 63u) << 6 | (p[1] & 63u), p += 2;
    else if (c >= 0xC0 && p[0]) c = (c & 31) << 6 | (p[0] & 63u), p += 1;
    *s = (const char *)p;
    return c;
}

int lang_has_cjk(const char *s) {
    while (s && *s) if (utf8_next(&s) >= 0x2E80) return 1;
    return 0;
}

static const u8 *glyph_rows(u32 cp) { /* (binary search: the file is sorted by codepoint) */
    int lo = 0, hi = g_nglyphs - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        const u8 *r = g_glyphs + 8 + m * GLYPH_REC;
        u32 c = r[0] | r[1] << 8 | (u32)r[2] << 16 | (u32)r[3] << 24;
        if (c == cp) return r + 4;
        if (c < cp) lo = m + 1; else hi = m - 1;
    }
    return NULL;
}

u32 lang_sign_tex(const char *s, f32 *u1, f32 *v1, f32 *aspect) {
    static struct { char s[64]; u32 tex; int w, tw; } cache[64]; /* (a copy of the text: the billboard asks with one character on its stack) */
    static int ncache;
    for (int i = 0; i < ncache; i++)
        if (!strcmp(cache[i].s, s)) {
            *u1 = (f32)cache[i].w / cache[i].tw, *v1 = 14.0f / 16.0f, *aspect = cache[i].w / 14.0f;
            return cache[i].tex;
        }
    /* the characters 12 px + 1 px between (a Latin letter or a space: 7 px), 1 px clear round it - 14 high, the texture 16 */
    int w = 1;
    for (const char *p = s; *p;) w += utf8_next(&p) >= 0x2E80 ? 13 : 7;
    int tw = 8;
    while (tw < w && tw < 256) tw *= 2;
    if (w > tw) w = tw;
    static u8 px[256 * 16 * 4];
    memset(px, 0, sizeof px);
    int x = 1;
    for (const char *p = s; *p;) {
        u32 c = utf8_next(&p);
        int cw = c >= 0x2E80 ? 13 : 7;
        if (c >= 0x2E80 && g_glyphs) {
            const u8 *rows = glyph_rows(c);
            for (int r = 0; rows && r < 12; r++) {
                u32 bits = rows[r * 2] | rows[r * 2 + 1] << 8;
                for (int q = 0; q < 12; q++)
                    if (bits & (0x8000u >> q) && x + q < tw) {
                        u8 *o = px + ((r + 1) * tw + x + q) * 4;
                        o[0] = o[1] = o[2] = o[3] = 255;
                    }
            }
        } else if (c > ' ' && c < 128) { /* a Latin letter in a Chinese text (OCTAN, DJ ...): the UI font's 5x7, a row lower */
            u8 g[7];
            font_glyph_rows((char)c, g);
            for (int r = 0; r < 7; r++)
                for (int q = 0; q < 5; q++)
                    if (g[r] & (0x10 >> q) && x + q < tw) {
                        u8 *o = px + ((r + 4) * tw + x + q) * 4;
                        o[0] = o[1] = o[2] = o[3] = 255;
                    }
        }
        x += cw;
    }
    u32 tex = r_texture_create_rgba(tw, 16, px);
    if (ncache < 64 && tex && strlen(s) < sizeof cache[0].s) snprintf(cache[ncache].s, sizeof cache[0].s, "%s", s), cache[ncache].tex = tex, cache[ncache].w = w, cache[ncache].tw = tw, ncache++;
    *u1 = (f32)w / tw, *v1 = 14.0f / 16.0f, *aspect = w / 14.0f;
    return tex;
}

const char *lang_file(char *out, size_t n, const char *path) {
    const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    if (!dot || (slash && dot < slash)) dot = path + strlen(path);
    snprintf(out, n, "%.*s_%s%s", (int)(dot - path), path, k_code[g_lang], dot);
    return out;
}
