/* the painted sign (paintsign.h) */
#include "paintsign.h"
#include "icons.h"
#include "keys.h"
#include "carvis.h"
#include "../render/render.h"
#include "../asset/meshbuild.h"
#include "../asset/model.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* the colours (index = the hex digit in the save file): white first - the board's empty canvas; a car's own paint starts all black */
#define EMPTY(pic) ((pic) ? 1 : 0)
static const u32 k_pal[16] = {0xF4F4F4, 0x1B1B1B, 0xC91A09, 0x6B3A1E, 0xF2CD37, 0xF07818, 0x2A8A3A, 0x8CD050,
                              0x1E50B8, 0x6CB4F0, 0x8A40C0, 0xF080B8, 0x9AA0A6, 0x50545C, 0xE8C8A0, 0x7A1010};
/* 19-12 (3: the player was painting and suddenly it was gone): no ANNULLER - every way out keeps the picture */
enum { BT_THIN, BT_THICK, BT_SAVE, BT_N };
static const char *k_btn[BT_N] = {"[PEN] THIN BRUSH", "[BRUSH] THICK BRUSH", "[OK] SAVE AND LEAVE"};

/* the pictures: [0] the board over the street, [1 + slot] a car's own paint (carvis.h CAR_ART) */
#define NPIC (1 + CAR_ART_N)
static u8 g_pic[NPIC][PS_CH][PS_CW];
#define C g_pic[P.who]
static u8 E[PS_CH][PS_CW]; /* the one being painted */
static struct {
    int who; /* which picture is open */
    int open, col, thick, ev, last_cx, last_cy, painting;
    f32 fx, fy, move_t, blink; /* the brush on the screen: 0..1 of its width / height */
    int sw, sh; f32 sc;        /* (the screen the last HUD was drawn on: the layout) */
} P;
static u32 g_dirty = ~0u; /* a bit a picture: its texture is out of date */
/* 21-12: the picture is a 64 x 32 texture on one two-sided board (before: a quad per run of cells in two 340 KB arenas) */
static Model *g_board;
static u32 g_tex, g_ctex[CAR_ART_N];
static u8 g_px[PS_CH][PS_CW][4];

typedef struct { f32 x, y, w, h; } Rect;
typedef struct { Rect canvas, pal[16], btn[BT_N]; f32 cell; } Layout;
static Layout layout(void) {
    Layout L;
    f32 sw = (f32)(P.sw > 0 ? P.sw : 640), sh = (f32)(P.sh > 0 ? P.sh : 360), sc = P.sc > 0 ? P.sc : 1.0f;
    f32 top = 22 * sc, bot = 34 * sc, m = 8 * sc;
    f32 sz = MIN((sh - top - bot) / 8.0f - 3 * sc, 30 * sc); /* the colours: 2 columns of 8 */
    f32 pw = 2 * sz + 3 * sc;
    for (int i = 0; i < 16; i++) L.pal[i] = (Rect){m + (i & 1) * (sz + 3 * sc), top + (i >> 1) * (sz + 3 * sc), sz, sz};
    f32 ax = m + pw + m, aw = sw - ax - m, ah = sh - top - bot - 4 * sc;
    L.cell = MIN(aw / PS_CW, ah / PS_CH);
    L.canvas = (Rect){ax + (aw - L.cell * PS_CW) * 0.5f, top + (ah - L.cell * PS_CH) * 0.5f, L.cell * PS_CW, L.cell * PS_CH};
    f32 bw = (sw - 2 * m) / BT_N;
    for (int i = 0; i < BT_N; i++) L.btn[i] = (Rect){m + i * bw + 2 * sc, sh - bot + 4 * sc, bw - 4 * sc, bot - 8 * sc};
    return L;
}
static int in_rect(Rect r, f32 x, f32 y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

void paintsign_init(Arena *a) {
    memset(g_pic, 0, sizeof g_pic);
    memset(&P, 0, sizeof P);
    P.col = 1; /* black */
    memset(g_px, 255, sizeof g_px);
    g_tex = r_texture_create_rgba(PS_CW, PS_CH, &g_px[0][0][0]);
    for (int k = 0; k < CAR_ART_N; k++) r_texture_repeat(g_ctex[k] = r_texture_create_rgba(PS_CW, PS_CH, &g_px[0][0][0]));
    MeshBuilder mb;
    g_board = NULL;
    if (g_tex && mb_begin(&mb, a, 40.0f)) {
        const f32 W = 16.0f, b1 = 17.0f + 16.0f, Z = 0.47f, H = 16.0f; /* (the cells: 0.5 square, PS_CW x PS_CH) */
        mb_texture(&mb, g_tex);
        /* the front (towards the way he came: local -z): his left is +x; the back (local +z): his left is -x */
        mb_quad_uv(&mb, v3(W, b1 - H, -Z), v3(W, b1, -Z), v3(-W, b1, -Z), v3(-W, b1 - H, -Z), 0, 1, 1, 0, 0xffffff, 1.0f);
        mb_quad_uv(&mb, v3(-W, b1 - H, Z), v3(-W, b1, Z), v3(W, b1, Z), v3(W, b1 - H, Z), 0, 1, 1, 0, 0xffffff, 1.0f);
        g_board = mb_finish(&mb, "painted picture");
    }
    g_dirty = ~0u;
}

int paintsign_near(const World *w, Vec3 p) {
    if (!w->psign_on) return 0;
    Vec3 d = v3_sub(p, w->psign_pc);
    return d.x * d.x + d.z * d.z < 4.5f * 4.5f && fabsf(d.y) < 4.0f;
}
static void open_pic(int who) {
    P.who = who;
    if (P.col == EMPTY(who)) P.col = !P.col; /* (a brush that shows on the empty canvas) */
    memcpy(E, C, sizeof E);
    P.open = 1, P.ev = 0, P.painting = 0, P.move_t = 0;
    P.fx = 0.55f, P.fy = 0.45f;
}
void paintsign_open(void) { open_pic(0); }
void paintsign_open_car(int slot, int fresh) {
    if (slot < 0 || slot >= CAR_ART_N) return;
    if (fresh) memset(g_pic[1 + slot], EMPTY(1 + slot), sizeof g_pic[0]);
    open_pic(1 + slot);
}
int paintsign_car(void) { return P.who - 1; }
u32 paintsign_car_tex(int slot) { return slot >= 0 && slot < CAR_ART_N ? g_ctex[slot] : 0; }
void paintsign_close(void) { /* (forced out - in a car, knocked out ...: the picture is kept too) */
    if (P.open) memcpy(C, E, sizeof E), g_dirty |= 1u << P.who;
    P.open = 0;
}
int paintsign_is_open(void) { return P.open; }
int paintsign_event(void) { return P.ev; }

static void dab(int cx, int cy) {
    int r = P.thick ? 2 : 0;
    for (int y = cy - r; y <= cy + r; y++)
        for (int x = cx - r; x <= cx + r; x++) {
            if (x < 0 || y < 0 || x >= PS_CW || y >= PS_CH) continue;
            if (r && (x - cx) * (x - cx) + (y - cy) * (y - cy) > 5) continue; /* (a round dab: 5 x 5 without the corners) */
            E[y][x] = (u8)P.col;
        }
}
static void stroke(int x0, int y0, int x1, int y1) { /* the cells between the last frame's brush and this one's (no gaps) */
    int n = MAX(abs(x1 - x0), abs(y1 - y0));
    for (int k = 0; k <= n; k++) dab(x0 + (n ? (x1 - x0) * k / n : 0), y0 + (n ? (y1 - y0) * k / n : 0));
}

int paintsign_update(const Input *in, f32 dt) {
    if (!P.open) return 0;
    P.ev = 0;
    P.blink += dt;
    Layout L = layout();
    f32 sw = (f32)(P.sw > 0 ? P.sw : 640), sh = (f32)(P.sh > 0 ? P.sh : 360);
    f32 mx = in->lx, my = -in->ly; /* (the stick: up is +ly) */
    if (in->held & BTN_LEFT) mx = -1;
    if (in->held & BTN_RIGHT) mx = 1;
    if (in->held & BTN_UP) my = -1;
    if (in->held & BTN_DOWN) my = 1;
    f32 ml = sqrtf(mx * mx + my * my);
    P.move_t = ml > 0.2f ? P.move_t + dt : 0;
    if (ml > 0.15f) {
        f32 v = 0.45f * sh * (P.move_t > 0.8f ? 1.8f : 1.0f) * MIN(ml, 1.0f) / ml; /* (px per second; faster after a moment) */
        P.fx = CLAMP(P.fx + mx * v * dt / sw, 0.0f, 1.0f);
        P.fy = CLAMP(P.fy + my * v * dt / sh, 0.0f, 1.0f);
    }
    f32 px = P.fx * sw, py = P.fy * sh;
    int press = (in->pressed & (BTN_X | BTN_A | BTN_FIRE)) != 0, held = (in->held & (BTN_X | BTN_A | BTN_FIRE)) != 0;
    if (in->pressed & (BTN_Y | BTN_BACK | BTN_B | BTN_START)) goto save; /* (out = saved: nothing is ever thrown away) */
    if (press) {
        for (int i = 0; i < 16; i++)
            if (in_rect(L.pal[i], px, py)) { P.col = i, P.ev = 1; return 0; }
        for (int i = 0; i < BT_N; i++)
            if (in_rect(L.btn[i], px, py)) {
                P.ev = 1;
                if (i == BT_THIN) P.thick = 0;
                if (i == BT_THICK) P.thick = 1;
                if (i == BT_SAVE) goto save;
                return 0;
            }
    }
    if (held && in_rect(L.canvas, px, py) && L.cell > 0) {
        int cx = CLAMP((int)((px - L.canvas.x) / L.cell), 0, PS_CW - 1), cy = CLAMP((int)((py - L.canvas.y) / L.cell), 0, PS_CH - 1);
        if (P.painting) stroke(P.last_cx, P.last_cy, cx, cy);
        else dab(cx, cy);
        P.last_cx = cx, P.last_cy = cy, P.painting = 1, P.ev = 2;
    } else P.painting = 0;
    return 0;
save:
    memcpy(C, E, sizeof E);
    g_dirty |= 1u << P.who;
    P.open = 0;
    return 1;
}

static void frame2d(Rect r, f32 b, u32 c) {
    r_quad2d(r.x - b, r.y - b, r.w + 2 * b, b, 0, 0, 0, 0, 0, c), r_quad2d(r.x - b, r.y + r.h, r.w + 2 * b, b, 0, 0, 0, 0, 0, c);
    r_quad2d(r.x - b, r.y, b, r.h, 0, 0, 0, 0, 0, c), r_quad2d(r.x + r.w, r.y, b, r.h, 0, 0, 0, 0, 0, c);
}

void paintsign_hud(int sw, int sh, f32 sc) {
    if (!P.open) return;
    P.sw = sw, P.sh = sh, P.sc = sc;
    Layout L = layout();
    char t[160];
    r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, 0x101820e8);
    const char *title = P.who ? "[CAR][PAINT] DRAW A PATTERN FOR THE CAR" : "[PAINT] DRAW ON THE BIG SIGN";
    f32 tw = icon_text_width(title, sc);
    icon_text_draw(title, 8 * sc, 6 * sc, sc, 0xF2CD37ff);
    /* the canvas: one quad per run of one colour in a row */
    frame2d(L.canvas, MAX(2.0f, 3 * sc), 0x4a2c16ff);
    for (int y = 0; y < PS_CH; y++)
        for (int x = 0; x < PS_CW;) {
            int x1 = x;
            while (x1 < PS_CW && E[y][x1] == E[y][x]) x1++;
            r_quad2d(L.canvas.x + x * L.cell, L.canvas.y + y * L.cell, (x1 - x) * L.cell, L.cell, 0, 0, 0, 0, 0, (k_pal[E[y][x] & 15] << 8) | 0xff);
            x = x1;
        }
    /* the colours */
    for (int i = 0; i < 16; i++) {
        r_quad2d(L.pal[i].x, L.pal[i].y, L.pal[i].w, L.pal[i].h, 0, 0, 0, 0, 0, (k_pal[i] << 8) | 0xff);
        frame2d(L.pal[i], MAX(1.0f, sc), 0x000000ff);
        if (i == P.col) frame2d(L.pal[i], MAX(2.0f, 3 * sc), fmodf(P.blink, 0.6f) < 0.4f ? 0xF2CD37ff : 0xffffffff);
    }
    /* the buttons (the brush in use lit) */
    f32 px = P.fx * sw, py = P.fy * sh;
    for (int i = 0; i < BT_N; i++) {
        Rect r = L.btn[i];
        int on = (i == BT_THIN && !P.thick) || (i == BT_THICK && P.thick), hov = in_rect(r, px, py);
        u32 bg = i == BT_SAVE ? 0x2f7a2ff0 : on ? 0x4070c0f0 : 0x303030f0;
        r_quad2d(r.x, r.y, r.w, r.h, 0, 0, 0, 0, 0, bg);
        if (on || hov) frame2d(r, MAX(2.0f, 2.5f * sc), hov ? 0xF2CD37ff : 0xffffffff);
        f32 s2 = MIN(r.h / 12.0f, (r.w - 8 * sc) / MAX(1.0f, icon_text_width(k_btn[i], 1.0f)));
        icon_text_draw(k_btn[i], r.x + (r.w - icon_text_width(k_btn[i], s2)) * 0.5f, r.y + (r.h - 8 * s2) * 0.5f, s2, 0xffffffff);
    }
    /* the brush: over the canvas the cells it paints, elsewhere a pointer; its colour beside it */
    if (in_rect(L.canvas, px, py)) {
        int cx = (int)((px - L.canvas.x) / L.cell), cy = (int)((py - L.canvas.y) / L.cell), r = P.thick ? 2 : 0;
        Rect b = {L.canvas.x + (cx - r) * L.cell, L.canvas.y + (cy - r) * L.cell, (2 * r + 1) * L.cell, (2 * r + 1) * L.cell};
        r_quad2d(b.x, b.y, b.w, b.h, 0, 0, 0, 0, 0, (k_pal[P.col] << 8) | 0xa0);
        frame2d(b, MAX(1.0f, sc), P.who || P.col == 1 ? 0xffffffff : 0x000000ff); /* (seen on the black canvas too) */
    }
    f32 ip = 2.2f * sc;
    r_quad2d(px - ip, py - ip, 2 * ip, 2 * ip, 0, 0, 0, 0, 0, 0x000000ff); /* a dot where it is ... */
    r_quad2d(px - ip * 0.5f, py - ip * 0.5f, ip, ip, 0, 0, 0, 0, 0, 0xffffffff);
    icon_draw(icon_find(P.thick ? "BRUSH" : "PEN", P.thick ? 5 : 3), px + 3 * sc, py - 12 * sc, sc * 1.1f); /* ... the brush at it */
    r_quad2d(px + 15 * sc, py - 4 * sc, 6 * sc, 6 * sc, 0, 0, 0, 0, 0, (k_pal[P.col] << 8) | 0xff);
    key_text(t, sizeof t, sw < 640 ? "{MOVE} MOVE  {X} PAINT / PICK  {Y} SAVE" : "{MOVE}: MOVE THE BRUSH   HOLD {X}: PAINT  ({X} ON A COLOUR: PICK IT)   {Y}: SAVE AND LEAVE");
    f32 room = sw - tw - 28 * sc, hs = MIN(sc * 0.85f, room / MAX(1.0f, icon_text_width(t, 1.0f))); /* (beside the title, never over it) */
    if (hs > sc * 0.45f) icon_text_draw(t, sw - icon_text_width(t, hs) - 8 * sc, 6 * sc + (8 * sc - 8 * hs) * 0.5f, hs, 0xd0d0d0ff);
}

/* the picture on the board: both faces, read the same way from each (the back mirrored in x) */
void paintsign_world_update(void) {
    if (!g_dirty) return;
    int who = 0;
    while (who < NPIC && !(g_dirty >> who & 1u)) who++; /* (one a frame) */
    if (who >= NPIC) { g_dirty = 0; return; }
    g_dirty &= ~(1u << who);
    u32 tex = who ? g_ctex[who - 1] : g_tex;
    if (!tex) return;
    for (int y = 0; y < PS_CH; y++)
        for (int x = 0; x < PS_CW; x++) {
            u32 c = k_pal[g_pic[who][y][x] & 15];
            g_px[y][x][0] = (u8)(c >> 16), g_px[y][x][1] = (u8)(c >> 8), g_px[y][x][2] = (u8)c, g_px[y][x][3] = 255;
        }
    r_gpu_wait(); /* (the 3DS GPU may still be drawing last frame's picture) */
    r_texture_update_rgba(tex, PS_CW, PS_CH, &g_px[0][0][0]);
}

void paintsign_draw(const World *w, Vec3 eye) {
    if (!w->psign_on || !g_board || v3_len(v3_sub(eye, w->psign_c)) > 700.0f) return;
    r_draw_model(g_board, &w->psign_xf);
}

/* pic: 0 the board, 1 + slot a car's own paint */
void paintsign_get_row(int pic, int r, char *out) {
    for (int x = 0; x < PS_CW; x++) out[x] = "0123456789abcdef"[g_pic[pic][r][x] & 15];
    out[PS_CW] = 0;
}
void paintsign_set_row(int pic, int r, const char *hex) {
    if (pic < 0 || pic >= NPIC || r < 0 || r >= PS_CH || !hex) return;
    for (int x = 0; x < PS_CW && hex[x]; x++) {
        char h = hex[x];
        int v = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
        if (v < 0) return;
        g_pic[pic][r][x] = (u8)v;
    }
    g_dirty |= 1u << pic;
}
int paintsign_blank(int pic) {
    for (int y = 0; y < PS_CH; y++)
        for (int x = 0; x < PS_CW; x++)
            if (g_pic[pic][y][x] != EMPTY(pic)) return 0;
    return 1;
}

void paintsign_test(const char *what) { /* a smiling face, a red heart and a blue stripe */
    (void)what;
    if (!P.open) paintsign_open();
    P.thick = 1;
    P.col = 4;
    for (int a = 0; a < 64; a++) dab(18 + (int)(10 * cosf(a * 0.0982f)), 16 + (int)(10 * sinf(a * 0.0982f)));
    P.col = 1, P.thick = 0;
    for (int y = 12; y < 15; y++) dab(14, y), dab(22, y);
    for (int a = 0; a < 20; a++) dab(18 + (int)(6 * cosf(0.4f + a * 0.12f)), 18 + (int)(4 * sinf(0.4f + a * 0.12f)));
    P.col = 2, P.thick = 0; /* a heart: two round tops, a point at the bottom */
    for (int y = 0; y < PS_CH; y++)
        for (int x = 0; x < PS_CW; x++) {
            f32 hx = (x - 46) / 8.0f, hy = (12 - y) / 8.0f, q = hx * hx + hy * hy - 1.0f;
            if (q * q * q - hx * hx * hy * hy * hy < 0) dab(x, y);
        }
    P.col = 8;
    stroke(2, 30, 61, 30);
    P.thick = 0, P.col = 1; /* (still open: the test saves with {START}) */
}
