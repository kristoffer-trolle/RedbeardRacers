/* round 71: the blank sign in front of the pirates' base (see signboard.h) */
#include "signboard.h"
#include "lang.h"
#include "combat.h"
#include "icons.h"
#include "keys.h"
#include "../asset/meshbuild.h"
#include "../asset/signfont.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define SIGN_MEM (96 * 1024)
#define SIGN_NEAR 8.0f /* how close he must stand ({X} and the hint) */

typedef struct { u32 c[2][SIGN_LEN]; int n[2]; } SignText;

typedef struct {
    Arena a;
    u8 *mem;
    Model *m;
    int dirty;
    SignText t; /* what it says */
} Board;
static struct {
    Board b[2];  /* 0 the sign in front of the base, 1 the billboard (16-12) */
    int cur;     /* the one being written on (2: a number plate, 16-12) */
    char plate[24]; /* the plate's text after OK */
    SignText e;  /* the text being written (the keyboard) */
    int open, line, row, col;
    f32 rep, blink;
    u32 rep_dir;
} S;

/* ---- the letters ---- */
/* which characters the sign can show: A-Z, ÆØÅ, digits, a few marks (lower case is made upper case) */
static u32 sign_char(u32 c) {
    if (c >= 0x2E80 && c < 0x10000) return c; /* (21-12: a Chinese character - only from a translated text, the keyboard has none) */
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c == 0xE6) c = 0xC6; /* æ */
    if (c == 0xF8) c = 0xD8; /* ø */
    if (c == 0xE5) c = 0xC5; /* å */
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == 0xC6 || c == 0xD8 || c == 0xC5) return c;
    if (c == ' ' || c == '!' || c == '?' || c == '.' || c == '-' || c == '+' || c == ',' || c == ':' || c == '\'') return c;
    return 0;
}

/* 3x5 pixels (Æ 5x5), the same blocky letters as the other signs */
static const char *glyph(u32 ch, int *w) {
    if (ch >= 0x2E80) { *w = 7; return NULL; } /* (Chinese: drawn as a little texture - build_bill) */
    static const char *az[26] = {"010101111101101", "110101110101110", "011100100100011", "110101101101110", "111100110100111",
                                 "111100110100100", "011100101101011", "101101111101101", "111010010010111", "001001001101010",
                                 "101101110101101", "100100100100111", "101111111101101", "110101101101101", "010101101101010",
                                 "110101110100100", "010101101111011", "110101110101101", "011100010001110", "111010010010010",
                                 "101101101101111", "101101101101010", "101101111111101", "101101010101101", "101101010010010",
                                 "111001010100111"};
    static const char *dg[10] = {"111101101101111", "010110010010111", "110001010100111", "110001010001110", "101101111001001",
                                 "111100110001110", "011100111101111", "111001010010010", "111101111101111", "111101111001110"};
    *w = 3;
    if (ch >= 'A' && ch <= 'Z') return az[ch - 'A'];
    if (ch >= '0' && ch <= '9') return dg[ch - '0'];
    switch (ch) {
    case 0xC6: *w = 5; return "0111110100111111010010111"; /* Æ */
    case 0xD8: return "011101111101110";                    /* Ø */
    case 0xC5: return "010010101111101";                    /* Å: the ring on top of a small A */
    case '!': return "010010010000010";
    case '?': return "110001010000010";
    case '.': return "000000000000010";
    case ',': return "000000000010100";
    case '-': return "000000111000000";
    case '+': return "000010111010000";
    case ':': return "000010000010000";
    case '\'': return "010010000000000";
    }
    return "000000000000000";
}

u32 signboard_char(u32 c) { return sign_char(c); }
const char *signboard_glyph(u32 ch, int *w) { return glyph(ch, w); }

static int utf8_put(char *o, int cap, int at, u32 c) {
    if (c < 0x80) { if (at + 1 < cap) o[at++] = (char)c; }
    else if (c >= 0x800) { if (at + 3 < cap) o[at++] = (char)(0xE0 | (c >> 12)), o[at++] = (char)(0x80 | ((c >> 6) & 0x3F)), o[at++] = (char)(0x80 | (c & 0x3F)); }
    else if (at + 2 < cap) { o[at++] = (char)(0xC0 | (c >> 6)); o[at++] = (char)(0x80 | (c & 0x3F)); }
    o[at] = 0;
    return at;
}
static void line_utf8(const SignText *t, int l, char *out, int cap) {
    int at = 0;
    out[0] = 0;
    for (int i = 0; i < t->n[l]; i++) at = utf8_put(out, cap, at, t->c[l][i]);
}

/* ---- the sign's model: posts, a board, the letters on both sides (rebuilt when the text changes) ---- */
static int line_cols(const SignText *t, int l) {
    int cols = 0, w;
    for (int i = 0; i < t->n[l]; i++) glyph(t->c[l][i], &w), cols += w + 1;
    return cols ? cols - 1 : 0;
}
/* one line in real letters round the middle c (r = the reader's right); 0 = it has Chinese in it: drawn character by character instead */
static int line_letters(MeshBuilder *mb, const SignText *t, int l, Vec3 c, Vec3 r, f32 h, f32 maxw, u32 ink) {
    char s[SIGN_LEN * 3 + 4];
    for (int i = 0; i < t->n[l]; i++) if (t->c[l][i] >= 0x2E80) return 0;
    line_utf8(t, l, s, sizeof s);
    if (s[0]) sign_text(mb, SF_SLAB, s, c, r, v3(0, 1, 0), h, maxw, ink);
    return 1;
}
static void build_bill(Board *B);
static void build(Board *B) {
    if (!B->mem) return;
    if (B->m) r_model_release(B->m), B->m = NULL;
    r_gpu_wait(); /* (19-12 (3): the 3DS GPU may still be drawing the old model from this arena) */
    arena_reset_to(&B->a, 0);
    if (B == &S.b[1]) { build_bill(B); return; }
    MeshBuilder mb;
    if (!mb_begin(&mb, &B->a, 9.0f)) return;
    const u32 wood = 0x6a4424, dark = 0x4a2c16, board = 0xEFE4C4, ink = 0x1E1E1E;
    for (int k = -1; k <= 1; k += 2) /* posts: beside the board (in front of it they hid the letters at the ends) */
        mb_box(&mb, v3(k * 6.1f - 0.3f, -0.6f, -0.3f), v3(k * 6.1f + 0.3f, 7.4f, 0.3f), wood);
    mb_box(&mb, v3(-5.8f, 2.4f, -0.22f), v3(5.8f, 7.2f, 0.22f), dark);   /* frame */
    mb_box(&mb, v3(-5.5f, 2.7f, -0.26f), v3(5.5f, 6.9f, 0.26f), board);  /* the white board */
    mb_box(&mb, v3(-6.6f, 7.4f, -0.45f), v3(6.6f, 7.7f, 0.45f), dark);   /* a small roof plank */
    int cols = MAX(line_cols(&B->t, 0), line_cols(&B->t, 1));
    f32 px = cols ? MIN(0.26f, 9.8f / (f32)cols) : 0.26f;
    int lines = B->t.n[1] ? 2 : 1;
    f32 mid = 4.8f, top = mid + (lines == 2 ? 6.0f : 2.5f) * px; /* (two lines: 5 + 2 + 5 rows, centred) */
    for (int l = 0; l < 2; l++) {
        int lc = line_cols(&B->t, l);
        f32 x0 = -lc * px * 0.5f, ytop = top - l * 7.0f * px, yc = lines == 2 ? 5.75f - l * 1.9f : 4.8f, h = lines == 2 ? 1.5f : 2.0f;
        if (line_letters(&mb, &B->t, l, v3(0, yc, 0.27f), v3(1, 0, 0), h, 10.2f, ink) && line_letters(&mb, &B->t, l, v3(0, yc, -0.27f), v3(-1, 0, 0), h, 10.2f, ink)) continue;
        int at = 0;
        for (int i = 0; i < B->t.n[l]; i++) {
            int w;
            const char *g = glyph(B->t.c[l][i], &w);
            if (!g) g = "00000000000000000000000000000000000";
            for (int r = 0; r < 5; r++)
                for (int q = 0; q < w;) {
                    if (g[r * w + q] != '1') { q++; continue; }
                    int e = q;
                    while (e < w && g[r * w + e] == '1') e++;
                    f32 xa = x0 + (at + q) * px, xb = x0 + (at + e) * px, y1 = ytop - r * px, y0 = y1 - px;
                    /* front (+z, read left to right) and back (-z, mirrored so it reads the right way round too) */
                    f32 z = 0.27f;
                    mb_quad(&mb, v3(xb, y0, z), v3(xb, y1, z), v3(xa, y1, z), v3(xa, y0, z), ink, 1.0f);
                    mb_quad(&mb, v3(-xb, y0, -z), v3(-xb, y1, -z), v3(-xa, y1, -z), v3(-xa, y0, -z), ink, 1.0f);
                    q = e;
                }
            at += w + 1;
        }
    }
    B->m = mb_finish(&mb, "sign");
    B->dirty = 0;
}

/* 16-12: the billboard's board - a red board in a yellow frame with
 * bulbs, gold and white letters with a dark shadow, on the front (the back plain). Local: x across (-13..13), y up (0..11),
 * the board's faces at z = +-0.35. Drawn after the night tint, so it shines in the dark. */
static void build_bill(Board *B) {
    MeshBuilder mb;
    if (!mb_begin(&mb, &B->a, 15.0f)) return;
    const f32 W = 13.0f, H = 11.0f, T = 0.3f;
    /* (16-12: only the front (+z) shows the text - the back is plain grey-brown steel) */
    const u32 BACK = 0x6e665c;
    mb_box(&mb, v3(-W - 0.6f, -0.6f, 0.0f), v3(W + 0.6f, H + 0.6f, T + 0.05f), 0xD9A52B); /* the yellow frame */
    mb_box(&mb, v3(-W - 0.6f, -0.6f, -T - 0.05f), v3(W + 0.6f, H + 0.6f, 0.0f), BACK);
    for (int sd = -1; sd <= 1; sd += 2) { /* the board: the front red; the back plain */
        f32 z = sd * (T + 0.06f);
        Vec3 p[4] = {v3(-W * sd, 0, z), v3(-W * sd, H, z), v3(W * sd, H, z), v3(W * sd, 0, z)};
        f32 uv[8] = {0};
        u32 c[4] = {0x8E2018, 0xA8261C, 0xA8261C, 0x8E2018};
        if (sd < 0) c[0] = c[3] = 0x5e5850, c[1] = c[2] = BACK;
        if (sd < 0) { Vec3 q = p[0]; p[0] = p[3], p[3] = q; q = p[1]; p[1] = p[2], p[2] = q; }
        mb_quad4(&mb, p, uv, c);
    }
    static const u32 bulb[4] = {0xFFF2B8, 0xE8C860, 0xFFF2B8, 0xE8C860};
    int nb = 0;
    for (f32 x = -W; x <= W + 0.01f; x += 1.3f, nb++) /* the bulbs round the frame */
        for (int e = 0; e < 2; e++) {
            f32 y = e ? H + 0.3f : -0.3f;
            mb_box(&mb, v3(x - 0.22f, y - 0.22f, 0.0f), v3(x + 0.22f, y + 0.22f, T + 0.3f), bulb[nb & 3]);
        }
    for (f32 y = 1.0f; y < H - 0.5f; y += 1.3f, nb++)
        for (int e = -1; e <= 1; e += 2)
            mb_box(&mb, v3(e * (W + 0.3f) - 0.22f, y - 0.22f, 0.0f), v3(e * (W + 0.3f) + 0.22f, y + 0.22f, T + 0.3f), bulb[nb & 3]);
    static const u32 ink[6] = {0xD9A52B, 0xD9A52B, 0xD9A52B, 0xD9A52B, 0xD9A52B, 0xD9A52B};
    int cols = MAX(line_cols(&B->t, 0), line_cols(&B->t, 1));
    int lines = B->t.n[1] ? 2 : 1;
    f32 py = lines == 2 ? 0.75f : 1.5f, px = cols ? MIN(py, 24.0f / (f32)cols) : py; /* (tall letters when the line is long) */
    if (py > px * 1.9f) py = px * 1.9f;
    f32 mid = H * 0.5f, top = mid + (lines == 2 ? 6.0f : 2.5f) * py;
    int ci = 0;
    for (int l = 0; l < 2; l++) {
        int lc = line_cols(&B->t, l);
        f32 x0 = -lc * px * 0.5f, ytop = top - l * 7.0f * py, yc = lines == 2 ? 7.9f - l * 4.8f : H * 0.5f, h = lines == 2 ? 3.9f : 6.0f;
        if (line_letters(&mb, &B->t, l, v3(0.16f, yc - 0.18f, T + 0.07f), v3(1, 0, 0), h, 24.0f, 0x141618)) { /* (a shadow under them) */
            line_letters(&mb, &B->t, l, v3(0, yc, T + 0.1f), v3(1, 0, 0), h, 24.0f, l ? 0xE8E6DC : 0xD9A52B);
            continue;
        }
        int at = 0;
        for (int i = 0; i < B->t.n[l]; i++) {
            int w;
            const char *g = glyph(B->t.c[l][i], &w);
            u32 col = ink[ci++ % 6];
            if (B->t.c[l][i] == ' ') ci--;
            if (!g) { /* a Chinese character: its own little texture (lang_sign_tex), 7 x 7 letter pixels round the line's middle */
                char one[8];
                one[utf8_put(one, sizeof one, 0, B->t.c[l][i])] = 0;
                f32 u1, v1, asp;
                u32 tex = lang_sign_tex(one, &u1, &v1, &asp);
                f32 xa = x0 + at * px, xb = xa + 7 * px, yc = ytop - 2.5f * py, h = 3.5f * py, z = T + 0.08f;
                if (tex) {
                    mb_texture(&mb, tex);
                    mb_quad_uv(&mb, v3(xb, yc - h, z), v3(xb, yc + h, z), v3(xa, yc + h, z), v3(xa, yc - h, z), u1, v1, 0, 0, col, 1.0f);
                    mb_texture(&mb, 0);
                }
                at += w + 1;
                continue;
            }
            for (int r = 0; r < 5; r++)
                for (int q = 0; q < w;) {
                    if (g[r * w + q] != '1') { q++; continue; }
                    int e = q;
                    while (e < w && g[r * w + e] == '1') e++;
                    f32 xa = x0 + (at + q) * px, xb = x0 + (at + e) * px, y1 = ytop - r * py, y0 = y1 - py, sh = px * 0.3f;
                    for (int sd = 1; sd <= 1; sd += 2) { /* the front (+z) only (the -z branch: the old mirrored back) */
                        f32 z = sd * (T + 0.08f), zs = sd * (T + 0.07f);
                        f32 a = sd * xa, b = sd * xb;
                        if (sd > 0) {
                            mb_quad(&mb, v3(b + sh, y0 - sh, zs), v3(b + sh, y1 - sh, zs), v3(a + sh, y1 - sh, zs), v3(a + sh, y0 - sh, zs), 0x101018, 1.0f);
                            mb_quad(&mb, v3(b, y0, z), v3(b, y1, z), v3(a, y1, z), v3(a, y0, z), col, 1.0f);
                        } else {
                            mb_quad(&mb, v3(b - sh, y0 - sh, zs), v3(b - sh, y1 - sh, zs), v3(a - sh, y1 - sh, zs), v3(a - sh, y0 - sh, zs), 0x101018, 1.0f);
                            mb_quad(&mb, v3(b, y0, z), v3(b, y1, z), v3(a, y1, z), v3(a, y0, z), col, 1.0f);
                        }
                    }
                    q = e;
                }
            at += w + 1;
        }
    }
    B->m = mb_finish(&mb, "billboard");
    B->dirty = 0;
}

void signboard_init(Arena *a) {
    for (int k = 0; k < 2; k++) {
        Board *B = &S.b[k];
        u32 sz = k ? 3 * SIGN_MEM : SIGN_MEM; /* (the billboard: shadows, both sides, bulbs) */
        if (!B->mem && (B->mem = (u8 *)arena_alloc(a, sz, 32))) arena_init(&B->a, B->mem, sz, k ? "billboard" : "sign");
        B->dirty = 1;
    }
    signboard_set(1, "YO-HO-HO!", "ARRR!"); /* 21-12: the same in every language (before: REDBEARD IS THE BEST, translated). (The billboard's first text, until he writes his own - the save file keeps that) */
}

static void set_line(SignText *t, int l, const char *s) {
    t->n[l] = 0;
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    while (*p && t->n[l] < SIGN_LEN) {
        u32 c = *p++;
        if (c >= 0xE0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) c = ((c & 0x0F) << 12) | ((p[0] & 0x3Fu) << 6) | (p[1] & 0x3F), p += 2;
        else if (c >= 0xC0 && (*p & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*p++ & 0x3F);
        else if (c >= 0x80) continue;
        if ((c = sign_char(c))) t->c[l][t->n[l]++] = c;
    }
    while (t->n[l] && t->c[l][t->n[l] - 1] == ' ') t->n[l]--; /* (no spaces at the end) */
    if (l == 0 && !t->n[0] && t->n[1]) { /* (just one line: it is the first) */
        memcpy(t->c[0], t->c[1], sizeof t->c[0]);
        t->n[0] = t->n[1], t->n[1] = 0;
    }
}
void signboard_set(int b, const char *l1, const char *l2) {
    Board *B = &S.b[b & 1];
    set_line(&B->t, 1, l2);
    set_line(&B->t, 0, l1);
    B->dirty = 1;
}
void signboard_get(int b, int line, char *out, int cap) { line_utf8(&S.b[b & 1].t, line & 1, out, cap); }

int signboard_near(const World *w, Vec3 p) {
    if (w->sign_at.y != 0 || w->sign_at.x != 0) {
        Vec3 d = v3_sub(p, w->sign_at);
        if (d.x * d.x + d.z * d.z < SIGN_NEAR * SIGN_NEAR && fabsf(d.y) < 7.0f) return 1;
    }
    if (w->bill_on) { /* the billboard: anywhere on its platform */
        Vec3 d = v3_sub(p, w->bill_p);
        if (d.x * d.x + d.z * d.z < 9.0f * 9.0f && fabsf(d.y) < 4.0f) return 2;
    }
    return 0;
}

void signboard_draw(const World *w, Vec3 eye, f32 now, int marker) {
    if (w->sign_at.x == 0 && w->sign_at.z == 0) return;
    Vec3 d = v3_sub(eye, w->sign_at);
    if (v3_dot(d, d) > 320.0f * 320.0f) return;
    Board *B = &S.b[0];
    if (B->dirty) build(B);
    if (!B->m) return;
    f32 cy = cosf(w->sign_yaw) * SIGN_SCALE, sy = sinf(w->sign_yaw) * SIGN_SCALE;
    Mat4 m = {{cy, 0, -sy, 0, 0, SIGN_SCALE, 0, 0, sy, 0, cy, 0, w->sign_at.x, w->sign_at.y, w->sign_at.z, 1}};
    r_draw_model(B->m, &m);
    if (marker) combat_marker(v3_add(w->sign_at, v3(0, 7.6f * SIGN_SCALE - 6.0f, 0)), now);
}

void billboard_draw(const World *w, Vec3 eye, f32 now, int marker) {
    if (!w->bill_on) return;
    Vec3 d = v3_sub(eye, w->bill_at);
    if (v3_dot(d, d) > 500.0f * 500.0f) return;
    Board *B = &S.b[1];
    if (B->dirty) build(B);
    if (!B->m) return;
    f32 cy = cosf(w->bill_yaw), sy = sinf(w->bill_yaw);
    Mat4 m = {{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, w->bill_at.x, w->bill_at.y, w->bill_at.z, 1}};
    r_draw_model(B->m, &m);
    if (marker) combat_marker(v3_add(w->bill_p, v3(0, 3.0f, 0)), now);
}

/* ---- the keyboard ---- */
enum { K_SPACE = 1, K_DEL, K_LINE, K_OK };
#define KROWS 5
#define KCOLS 11
typedef struct { u32 ch; int sp, w; } Key; /* ch (a letter) or sp (a special key), w in key widths */
static const u32 k_chars[KROWS - 1][KCOLS] = {
    {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K'},
    {'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V'},
    {'W', 'X', 'Y', 'Z', 0xC6, 0xD8, 0xC5, '!', '?', '.', '-'},
    {'1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '+'},
};
static const int k_sp[4] = {K_SPACE, K_DEL, K_LINE, K_OK}, k_spw[4] = {4, 2, 2, 3}; /* the bottom row */
static Key key_at(int r, int c) {
    Key k = {0, 0, 1};
    if (r < KROWS - 1) k.ch = k_chars[r][c];
    else k.sp = k_sp[c], k.w = k_spw[c];
    return k;
}
static int row_len(int r) { return r < KROWS - 1 ? KCOLS : 4; }
static int kw(int r, int c) { return key_at(r, c).w; }
static f32 key_mid(int r, int c) { /* in key widths from the left */
    f32 x = 0;
    for (int i = 0; i < c; i++) x += (f32)kw(r, i);
    return x + kw(r, c) * 0.5f;
}

void signboard_open_plate(const char *cur) {
    signboard_open(0);
    S.cur = 2;
    set_line(&S.e, 1, "");
    set_line(&S.e, 0, cur);
    if (S.e.n[0] > PLATE_LEN) S.e.n[0] = PLATE_LEN;
    S.line = 0;
}
int signboard_is_plate(void) { return S.cur == 2; }
void signboard_plate_text(char *out, int cap) { snprintf(out, (size_t)cap, "%s", S.plate); }

void signboard_open(int b) {
    S.cur = b & 1;
    S.e = S.b[S.cur].t;
    S.open = 1;
    S.line = S.e.n[1] || S.e.n[0] >= SIGN_LEN ? 1 : 0;
    S.row = 0, S.col = 0;
    S.rep = 0, S.rep_dir = 0, S.blink = 0;
    plat_text_mode(1);
}
void signboard_close(void) {
    if (!S.open) return;
    S.open = 0;
    plat_text_mode(0);
}
int signboard_is_open(void) { return S.open; }

static int g_event;
int signboard_event(void) { int e = g_event; g_event = 0; return e; }

static void type_char(u32 c) {
    if (!(c = sign_char(c))) return;
    if (S.cur == 2 && S.e.n[0] >= PLATE_LEN) { g_event = 2; return; } /* (a plate: one short line) */
    if (S.e.n[S.line] >= SIGN_LEN) {
        if (S.line == 1) { g_event = 2; return; } /* (full) */
        S.line = 1;
    }
    if (c == ' ' && S.e.n[S.line] == 0) return; /* (no space first on a line) */
    S.e.c[S.line][S.e.n[S.line]++] = c;
    g_event = 1;
}
static void del_char(void) {
    if (S.e.n[S.line] == 0 && S.line == 1) S.line = 0; /* (an empty second line: back to the first) */
    if (S.e.n[S.line] > 0) S.e.n[S.line]--, g_event = -1;
}
static int finish(void) {
    char a[48], b[48];
    line_utf8(&S.e, 0, a, sizeof a);
    line_utf8(&S.e, 1, b, sizeof b);
    if (S.cur == 2) { /* the plate: the game takes the text (and the gold) */
        while (S.e.n[0] && S.e.c[0][S.e.n[0] - 1] == ' ') S.e.n[0]--;
        line_utf8(&S.e, 0, S.plate, sizeof S.plate);
        signboard_close();
        return 1;
    }
    signboard_set(S.cur, a, b);
    signboard_close();
    return 1;
}

void signboard_test_type(const char *utf8) {
    const unsigned char *p = (const unsigned char *)utf8;
    if (*p == '~') S.e.n[0] = S.e.n[1] = 0, S.line = 0, p++; /* ('~' first: a clean board) */
    while (*p) {
        u32 c = *p++;
        if (c >= 0xE0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) c = ((c & 0x0F) << 12) | ((p[0] & 0x3Fu) << 6) | (p[1] & 0x3F), p += 2;
        else if (c >= 0xC0 && (*p & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*p++ & 0x3F);
        if (c == '|') { S.line = 1; continue; }
        type_char(c);
    }
}

int signboard_update(const Input *in, f32 dt) {
    if (!S.open) return 0;
    S.blink += dt;
    for (u32 c; (c = plat_text_char());) { /* a real keyboard (PC) */
        if (c == '\b') del_char();
        else type_char(c);
    }
    /* moving round the keys: d-pad / arrows / the stick (held: repeats) */
    u32 dir = in->pressed & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN);
    u32 hold = (in->held & (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN)) | (in->lx < -0.5f ? BTN_LEFT : 0) | (in->lx > 0.5f ? BTN_RIGHT : 0) |
               (in->ly > 0.5f ? BTN_UP : 0) | (in->ly < -0.5f ? BTN_DOWN : 0);
    if (hold && hold == S.rep_dir) {
        if ((S.rep -= dt) <= 0) dir |= hold, S.rep = 0.11f;
    } else {
        if (hold && !dir) dir = hold; /* (the stick: at once) */
        S.rep = 0.38f;
        S.rep_dir = hold;
    }
    if (dir & (BTN_LEFT | BTN_RIGHT)) {
        int n = row_len(S.row);
        S.col = (S.col + ((dir & BTN_RIGHT) ? 1 : n - 1)) % n;
    }
    if (dir & (BTN_UP | BTN_DOWN)) {
        f32 x = key_mid(S.row, S.col);
        S.row = (S.row + ((dir & BTN_DOWN) ? 1 : KROWS - 1)) % KROWS;
        int best = 0;
        f32 bd = 1e9f;
        for (int c = 0; c < row_len(S.row); c++) {
            f32 d = fabsf(key_mid(S.row, c) - x);
            if (d < bd) bd = d, best = c;
        }
        S.col = best;
    }
    if (dir) g_event = 3;
    if (in->pressed & BTN_START) return finish(); /* (Enter / Start: done) */
    if ((in->pressed & (BTN_Y | BTN_BACK)) || (plat_ctrl() == CTRL_GC && (in->pressed & BTN_B))) { /* away without changing it */
        signboard_close();
        return 2;
    }
    if (in->pressed & (BTN_X | BTN_A)) {
        const Key kk = key_at(S.row, S.col), *k = &kk;
        if (k->ch) type_char(k->ch);
        else if (k->sp == K_SPACE) type_char(' ');
        else if (k->sp == K_DEL) del_char();
        else if (k->sp == K_LINE && S.cur == 2) S.e.n[0] = 0, g_event = -1; /* (the plate: wipe it - none) */
        else if (k->sp == K_LINE) S.line ^= 1, g_event = 3;
        else if (k->sp == K_OK) return finish();
    }
    return 0;
}


void signboard_hud(int sw, int sh, f32 sc) {
    if (!S.open) return;
    char t[160];
    r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, 0x000000a0);
    /* the board with the two lines (as it will look), the line being written marked */
    f32 bw = MIN(sw * 0.86f, sh * 1.5f), bx = (sw - bw) * 0.5f, by = sh * 0.05f, lh = sh * 0.1f, bh = lh * 2 + 10 * sc;
    const int pl = S.cur == 2; /* (the number plate: white with a red edge and a blue strip, one line, big) */
    r_quad2d(bx - 4 * sc, by - 4 * sc, bw + 8 * sc, bh + 8 * sc, 0, 0, 0, 0, 0, pl ? 0xC8241Cff : 0x4a2c16ff);
    r_quad2d(bx, by, bw, bh, 0, 0, 0, 0, 0, pl ? 0xF8F8F8ff : 0xEFE4C4ff);
    if (pl) {
        r_quad2d(bx, by, bw * 0.08f, bh, 0, 0, 0, 0, 0, 0x1f4fb8ff);
        line_utf8(&S.e, 0, t, sizeof t);
        f32 ts = bh * 0.6f / 8.0f, tw = font_width(t, ts);
        if (tw > bw * 0.8f) ts *= bw * 0.8f / tw, tw = font_width(t, ts);
        f32 tx = bx + bw * 0.08f + (bw * 0.92f - tw) * 0.5f, ty = by + (bh - 8 * ts) * 0.5f;
        font_draw(t, tx, ty, ts, 0x101010ff);
        if (fmodf(S.blink, 0.8f) < 0.5f && S.e.n[0] < PLATE_LEN) r_quad2d(tx + tw + ts, ty - ts, 2 * ts, 10 * ts, 0, 0, 0, 0, 0, 0xC91A09ff);
    }
    for (int l = 0; l < 2 && !pl; l++) {
        f32 ly = by + 5 * sc + l * lh;
        if (l == S.line) r_quad2d(bx + 2 * sc, ly, bw - 4 * sc, lh, 0, 0, 0, 0, 0, 0xF2CD3760);
        line_utf8(&S.e, l, t, sizeof t);
        f32 ts = lh / 11.0f, tw = font_width(t, ts);
        if (tw > bw - 40 * sc) ts *= (bw - 40 * sc) / tw, tw = font_width(t, ts);
        f32 tx = bx + (bw - tw) * 0.5f, ty = ly + (lh - 8 * ts) * 0.5f;
        font_draw(t, tx, ty, ts, 0x1E1E1Eff);
        if (l == S.line && fmodf(S.blink, 0.8f) < 0.5f && S.e.n[l] < SIGN_LEN) /* the cursor */
            r_quad2d(tx + tw + ts, ty - ts, 2 * ts, 10 * ts, 0, 0, 0, 0, 0, 0xC91A09ff);
        snprintf(t, sizeof t, "%d", l + 1);
        font_draw(t, bx + 6 * sc, ly + (lh - 8 * sc) * 0.5f, sc, 0x8a6038ff);
    }
    /* the keys */
    f32 ky = by + bh + 14 * sc, kh = MIN((sh - ky - 22 * sc) / KROWS, bw / KCOLS), kwid = bw / KCOLS, gap = MAX(2.0f, 2 * sc);
    for (int r = 0; r < KROWS; r++) {
        f32 x = bx;
        for (int c = 0; c < row_len(r); c++) {
            const Key kk = key_at(r, c), *k = &kk;
            f32 w = kw(r, c) * kwid, y = ky + r * kh;
            int on = r == S.row && c == S.col;
            u32 bg = k->sp == K_OK ? 0x2f7a2ff0 : k->sp == K_DEL ? 0x8a2a20f0 : k->sp ? 0x30508af0 : 0x303030f0;
            r_quad2d(x + gap, y + gap, w - 2 * gap, kh - 2 * gap, 0, 0, 0, 0, 0, bg);
            if (on) ui_frame2d(x + gap * 0.5f, y + gap * 0.5f, w - gap, kh - gap, MAX(2.0f, 2.5f * sc), 0xF2CD37ff);
            const char *lb = t;
            if (k->ch) utf8_put(t, sizeof t, 0, k->ch);
            else lb = k->sp == K_SPACE ? "SPACE" : k->sp == K_DEL ? "< DELETE" : k->sp == K_LINE ? (pl ? "[X] CLEAR" : S.line ? "[UP] LINE 1" : "[DOWN] LINE 2") : "[OK] OK";
            f32 s2 = MIN(kh / 12.0f, (w - 4 * gap) / MAX(1.0f, icon_text_width(lb, 1.0f)));
            icon_text_draw(lb, x + (w - icon_text_width(lb, s2)) * 0.5f, y + (kh - 8 * s2) * 0.5f, s2, on ? 0xF2CD37ff : 0xffffffff);
            x += w;
        }
    }
    key_text(t, sizeof t, sw < 640 ? "{MOVE} MOVE  {X} PRESS  {Y} BACK" : "{MOVE}: MOVE   {X}: PRESS THE KEY   {Y}: BACK");
    if (plat_ctrl() == CTRL_KEYBOARD) snprintf(t, sizeof t, "%s", sw < 640 ? "TYPE  ENTER: OK  ESC: BACK" : "TYPE ON THE KEYBOARD   ENTER: OK   ESC: BACK");
    f32 hs = MIN(sc, (sw - 12 * sc) / MAX(1.0f, icon_text_width(t, 1.0f)));
    icon_text_draw(t, (sw - icon_text_width(t, hs)) * 0.5f, sh - 12 * sc, hs, 0xd0d0d0ff);
}
