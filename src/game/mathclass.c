/* 16-12: the pirate maths school's sums (see mathclass.h) */
#include "mathclass.h"
#include "icons.h"
#include "keys.h"
#include "../asset/model.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MATH_NEAR 5.0f
#define MOOD_T 1.6f /* how long the answer shows before the next sum */

static struct {
    int open, level, a, b, ch[4], sel, picked, right;
    f32 mood_t, spin;
    u32 rng;
    u32 happy, angry;
    int op;          /* 22-12: 0 +, 1 -, 2 x */
    int safe;        /* one sum, then closed: 1 a money safe (right = SAFE_GOLD gold), 2 a parked car's lock */
    f32 think_t;     /* how long the sum has been up (fast and right: a step harder) */
} M = {0, 0, 0, 0, {0}, 0, -1, 0, 0, 0, 0x2468aceu, 0, 0, 0, 0, 0};

/* The player's level - a guess at how good he is at sums, one and the same for the safes, the locked cars and the school, and kept
 * in the save file. The first sum ever: 1 + 2. Right (quickly, under SAFE_FAST s): one step harder; right but slowly: a step harder
 * after SAFE_ROW right in a row. Wrong: one step easier for the next sum, and after a right one back at the level that went wrong -
 * so high up there are sums he can do and sums that are too hard, mixed. */
#define SAFE_FAST 12.0f
#define SAFE_ROW 2
static int g_safe_lv, g_safe_back = -1, g_safe_first = 1, g_safe_row; /* (row: right in a row at this level) */


static u32 mrnd(void) {
    M.rng ^= M.rng << 13, M.rng ^= M.rng >> 17, M.rng ^= M.rng << 5;
    return M.rng;
}

void math_init(void) {
    M.happy = M.angry = 0; /* (the faces: the figure's own expressions, Actor.expr) */
}

/* a sum at the current level: the numbers grow with it (1 + 2, 2 + 3 .. 15 + 5), then small take-aways that grow, then mixed */
static void make_sum(void) {
    int L = M.level;
    M.op = 0;
    M.think_t = 0;
    /* 0-9: only plus, from 1 + 2 up to about 15 + 5. 10-17: take-aways, from small numbers again (2 - 1 .. 15 - 5), one sum in four a
     * plus. From 18 all of it mixed, with times tables */
    int minus = L >= 18 ? mrnd() % 2u == 0 : L >= 10 && mrnd() % 4u != 0;
    if (L == 10) minus = 1;
    if (L >= 18 && mrnd() % 3u == 0) { /* times tables (2..5 x 2..10) */
        M.op = 2;
        M.a = 2 + (int)(mrnd() % (u32)MIN(4, 1 + (L - 18) / 2 + 1));
        M.b = 2 + (int)(mrnd() % 9u);
    } else if (minus) { /* (the answer never under 1) */
        M.op = 1;
        int m = L - 10, hi = L >= 18 ? 15 + (L - 18) * 2 : 3 + m * 7 / 4, lo = MAX(2, hi / 2);
        M.a = lo + (int)(mrnd() % (u32)(hi - lo + 1));
        M.b = 1 + (int)(mrnd() % (u32)MIN(M.a - 1, L >= 18 ? 9 : 1 + (m + 1) / 2));
    }
    if (M.op) {
        int c = M.op == 1 ? M.a - M.b : M.a * M.b, n = 1;
        M.ch[0] = c;
        while (n < 4) {
            int d = c + (int)(mrnd() % 7u) - 3;
            int dup = d < 0 || d == c;
            for (int i = 0; i < n; i++) dup |= M.ch[i] == d;
            if (!dup) M.ch[n++] = d;
        }
        for (int i = 3; i > 0; i--) {
            int j = (int)(mrnd() % (u32)(i + 1)), t = M.ch[i];
            M.ch[i] = M.ch[j], M.ch[j] = t;
        }
        M.sel = 0;
        M.picked = -1;
        return;
    }
    static const u8 k_hi[10] = {1, 2, 3, 4, 5, 7, 9, 11, 13, 15}, k_b[10] = {2, 3, 3, 3, 4, 4, 5, 5, 5, 5}; /* the biggest of each number */
    int hi = L < 10 ? k_hi[L] : L < 18 ? 10 : 15 + (L - 18) * 2, hb = L < 10 ? k_b[L] : L < 18 ? 5 : 9 + (L - 18) * 2, lo = MAX(1, hi / 2);
    M.a = lo + (int)(mrnd() % (u32)(hi - lo + 1));
    M.b = 1 + (int)(mrnd() % (u32)hb);
    if (L == 0) M.a = 1 + (int)(mrnd() % 2u), M.b = 1 + (int)(mrnd() % 2u); /* (1 + 1 .. 2 + 2) */
    if (L == 1) M.b = MAX(2, M.b); /* (2 + 3) */
    if (L < 6 && mrnd() % 2u) { int t = M.a; M.a = M.b, M.b = t; }
    int c = M.a + M.b, n = 1;
    M.ch[0] = c;
    while (n < 4) { /* three wrong answers close to it */
        int d = c + (int)(mrnd() % 7u) - 3;
        int dup = d < 0 || d == c;
        for (int i = 0; i < n; i++) dup |= M.ch[i] == d;
        if (!dup) M.ch[n++] = d;
    }
    for (int i = 3; i > 0; i--) { /* shuffled */
        int j = (int)(mrnd() % (u32)(i + 1)), t = M.ch[i];
        M.ch[i] = M.ch[j], M.ch[j] = t;
    }
    M.sel = 0;
    M.picked = -1;
}

static void new_sum(void) { /* (never the same sum twice in a row) */
    int a = M.a, b = M.b, op = M.op;
    for (int k = 0; k < 8; k++) {
        make_sum();
        if (M.op != op || !((M.a == a && M.b == b) || (M.a == b && M.b == a))) break;
    }
}

static int answer(void) { return M.op == 1 ? M.a - M.b : M.op == 2 ? M.a * M.b : M.a + M.b; }

int math_near(const World *w, Vec3 p) {
    if (!w->math_on) return 0;
    Vec3 d = v3_sub(p, w->math_p);
    return d.x * d.x + d.z * d.z < MATH_NEAR * MATH_NEAR && fabsf(d.y) < 4.0f;
}
void math_open(void) {
    M.open = 1, M.safe = 0;
    M.level = g_safe_lv;
    M.rng ^= (u32)(plat_time() * 1000.0);
    if (TESTENV("BRW_SHOT")) M.rng = 0x2468aceu; /* (tests: the same sums) */
    new_sum();
}
void math_close(void) { M.open = 0, M.safe = 0; }
void math_open_safe(void) {
    M.open = 1, M.safe = 1;
    M.level = g_safe_lv;
    M.rng ^= (u32)(plat_time() * 1000.0);
    if (TESTENV("BRW_SHOT")) M.rng = 0x13579bdu;
    new_sum();
    if (g_safe_first) { /* (the very first: 1 + 2) */
        int c[4] = {2, 3, 4, 1};
        M.op = 0, M.a = 1, M.b = 2;
        for (int i = 0; i < 4; i++) M.ch[i] = c[i];
        g_safe_first = 0;
    }
}
void math_open_lock(void) { math_open_safe(), M.safe = 2; }
int math_is_safe(void) { return M.open && M.safe; }
int math_is_lock(void) { return M.open && M.safe == 2; }
int math_safe_level(void) { return g_safe_lv; }
void math_set_level(int lv) { g_safe_lv = CLAMP(lv, 0, MATH_MAX_LEVEL), g_safe_back = -1, g_safe_row = 0, g_safe_first = g_safe_lv == 0; }
void math_safe_reset(void) { g_safe_lv = 0, g_safe_back = -1, g_safe_first = 1, g_safe_row = 0; }
static void safe_result(int right) /* (every answer: safe, car or school) */ {
    if (right) {
        if (g_safe_back > g_safe_lv) g_safe_lv = g_safe_back, g_safe_row = 0; /* (back up to the one that went wrong) */
        else if (++g_safe_row >= SAFE_ROW || M.think_t < SAFE_FAST) g_safe_lv++, g_safe_row = 0;
        g_safe_back = -1, g_safe_lv = MIN(g_safe_lv, MATH_MAX_LEVEL);
    } else {
        g_safe_back = g_safe_lv, g_safe_row = 0;
        g_safe_lv = MAX(0, g_safe_lv - 1);
    }
}
int math_is_open(void) { return M.open; }
int math_level(void) { return M.level; }
void math_test_right(void) { for (int i = 0; i < 4; i++) if (M.ch[i] == answer()) M.sel = i; }
void math_test_wrong(void) { for (int i = 0; i < 4; i++) if (M.ch[i] != answer()) M.sel = i; }

int math_update(const Input *in, f32 dt) {
    if (!M.open) return 0;
    M.spin += dt;
    if (M.picked >= 0) { /* showing the answer: glad or cross, then the next sum (a safe: closed) */
        if ((M.mood_t -= dt) <= 0) {
            if (M.safe) { M.open = 0, M.safe = 0; return 2; }
            M.level = g_safe_lv;
            new_sum();
        }
        if (in->pressed & (BTN_Y | BTN_BACK)) { math_close(); return 2; }
        return 0;
    }
    M.think_t += dt;
    static int latch; /* (the stick: one step per push) */
    int sl = in->lx < -0.5f && !latch, sr = in->lx > 0.5f && !latch;
    if (fabsf(in->lx) > 0.5f) latch = 1;
    else if (fabsf(in->lx) < 0.3f) latch = 0;
    if ((in->pressed & BTN_LEFT) || sl) M.sel = (M.sel + 3) % 4;
    if ((in->pressed & BTN_RIGHT) || sr) M.sel = (M.sel + 1) % 4;
    if (in->pressed & BTN_UP) M.sel = (M.sel + 2) % 4;
    if (in->pressed & BTN_DOWN) M.sel = (M.sel + 2) % 4;
    for (u32 ch; (ch = plat_text_char());) /* (PC: a typed number picks the answer with it) */
        if (ch >= '0' && ch <= '9')
            for (int i = 0; i < 4; i++)
                if (M.ch[i] % 10 == (int)(ch - '0') && M.ch[i] < 10) M.sel = i;
    if ((in->pressed & (BTN_Y | BTN_BACK)) || (plat_ctrl() == CTRL_GC && (in->pressed & BTN_B))) { math_close(); return 2; }
    if (in->pressed & (BTN_X | BTN_A | BTN_START)) {
        M.picked = M.sel;
        M.right = M.ch[M.sel] == answer();
        M.mood_t = M.safe && !M.right ? MOOD_T * 1.4f : MOOD_T; /* (wrong at a safe: a moment to see the right one) */
        safe_result(M.right), g_safe_first = 0;
        return M.right ? 1 : -1;
    }
    return 0;
}

static f32 g_aspect = 1.78f;
void math_draw3d(const Actor *hero, Vec3 eye, Vec3 fwd, f32 dt) {
    if (!M.open || !hero) return;
    static Actor a;
    a = *hero;
    Vec3 fw = v3_norm(fwd), right = v3_norm(v3(-fw.z, 0, fw.x)), up = v3_cross(right, fw);
    f32 side = 0.66f * 6.0f * tanf(0.525f) * g_aspect;
    a.draw_scale = 0.5f;
    a.pos = v3_add(eye, v3_add(v3_scale(fw, 6.0f), v3_add(v3_scale(right, side), v3_scale(up, -1.6f))));
    a.yaw = atan2f(fw.z, -fw.x) + 0.25f * sinf(M.spin * 1.3f);
    a.speed = 0, a.on_ground = 1, a.vel = v3(0, 0, 0), a.aim = 0, a.on_ladder = 0, a.sit = 0;
    a.expr = M.picked >= 0 ? (M.right ? EXPR_HAPPY : EXPR_ANGRY) : EXPR_DEFAULT;
    a.expr_timer = 10.0f, a.blink_timer = 1.0f;
    if (M.picked >= 0 && M.right) a.pos.y += fabsf(sinf((MOOD_T - M.mood_t) * 9.0f)) * 0.5f; /* (a happy hop) */
    actor_animate(&a, dt);
    r_fog(0);
    r_depth_near(1);
    actor_draw(&a);
    r_depth_near(0);
    r_fog(1);
}

static void coins(f32 x, f32 y, f32 r, int n, int per_row) { /* n gold coins to count, rows of per_row */
    for (int i = 0; i < n; i++) {
        f32 cx = x + (i % per_row) * r * 2.4f, cy = y + (i / per_row) * r * 2.4f;
        r_quad2d(cx, cy, r * 2, r * 2, 0, 0, 0, 0, 0, 0x8a6a10ff);
        r_quad2d(cx + r * 0.25f, cy + r * 0.25f, r * 1.5f, r * 1.5f, 0, 0, 0, 0, 0, 0xF2CD37ff);
    }
}

void math_hud(int sw, int sh, f32 sc, int gold) {
    if (!M.open) return;
    g_aspect = sh > 0 ? (f32)sw / (f32)sh : 1.78f;
    char t[96];
    const f32 W = sw * 0.68f;
    r_quad2d(0, 0, W, (f32)sh, 0, 0, 0, 0, 0, 0x000000a0);
    /* 22-12: laid out from the bottom up - the key line, the four answers (a fifth of the screen: on the 3DS they were 5 pixels
     * high), then the blackboard; the level and the gold in a row of their own over the sum (they covered it on the 3DS) */
    const f32 keys_h = 14 * sc, gap = 6 * sc, ah = MAX(sh * 0.2f, 20 * sc);
    f32 bx = W * 0.05f, by = 8 * sc, bw = W * 0.9f, bh = sh - by - keys_h - ah - 3 * gap;
    r_quad2d(bx - 6 * sc, by - 6 * sc, bw + 12 * sc, bh + 12 * sc, 0, 0, 0, 0, 0, 0x7a5030ff);
    r_quad2d(bx, by, bw, bh, 0, 0, 0, 0, 0, 0x1e4a32ff);
    static const char k_op[3] = {'+', '-', 'X'};
    snprintf(t, sizeof t, "%d %c %d = ?", M.a, k_op[M.op], M.b);
    if (M.picked >= 0 && M.right) snprintf(t, sizeof t, "%d %c %d = %d", M.a, k_op[M.op], M.b, answer());
    const f32 hdr = 13 * sc; /* (the level / gold row) */
    f32 ts = MIN(bh * 0.3f / 8.0f, bw * 0.9f / MAX(1.0f, font_width(t, 1.0f)));
    f32 tw = font_width(t, ts), ty = by + hdr + MAX(2 * sc, bh * 0.05f);
    font_draw(t, bx + (bw - tw) * 0.5f, ty, ts, 0xF4F4E8ff);
    if (M.op == 0 && M.a + M.b <= 20) { /* coins to count under the two numbers */
        char na[16], nb[16];
        snprintf(na, sizeof na, "%d + ", M.a);
        snprintf(nb, sizeof nb, "%d", M.a);
        f32 r = MIN(bh * 0.05f, bw * 0.4f / 12.0f), cy = ty + 8 * ts + bh * 0.06f;
        f32 xa = bx + (bw - tw) * 0.5f, xb = xa + font_width(na, ts);
        coins(xa, cy, r, M.a, 5);
        coins(xb, cy, r, M.b, 5);
        (void)nb;
    }
    snprintf(t, sizeof t, M.safe == 2 ? "[LOCK] [STAR] %d" : M.safe ? "[SAFE] [STAR] %d" : "[STAR] %d", M.level + 1); /* which sum (the level); a safe: its icon */
    icon_text_draw(t, bx + 4 * sc, by + 3 * sc, sc, 0xF2CD37ff);
    /* the four answers */
    f32 ay = by + bh + gap * 2, aw = (bw - 3 * gap) / 4.0f;
    for (int i = 0; i < 4; i++) {
        f32 x = bx + i * (aw + gap);
        u32 bg = 0x303848f0;
        if (M.picked == i) bg = M.right ? 0x2f8a3af0 : 0xa02a20f0;
        else if (M.picked >= 0 && M.ch[i] == answer() && !M.right) bg = 0x30503af0;
        r_quad2d(x, ay, aw, ah, 0, 0, 0, 0, 0, bg);
        if (i == M.sel && M.picked < 0) ui_frame2d(x - 2 * sc, ay - 2 * sc, aw + 4 * sc, ah + 4 * sc, 3 * sc, 0xF2CD37ff);
        snprintf(t, sizeof t, "%d", M.ch[i]);
        f32 s2 = MIN(ah * 0.65f / 8.0f, aw * 0.8f / MAX(1.0f, font_width(t, 1.0f)));
        font_draw(t, x + (aw - font_width(t, s2)) * 0.5f, ay + (ah - 8 * s2) * 0.5f, s2, 0xffffffff);
    }
    if (M.picked >= 0) { /* a big tick or cross on the board */
        char mk_s[40];
        if (M.safe == 2) snprintf(mk_s, sizeof mk_s, "[OK] [CAR]");
        else snprintf(mk_s, sizeof mk_s, "[OK] +%d [GOLD]", M.safe ? SAFE_GOLD : 1);
        const char *mk = M.right ? mk_s : "[X]";
        f32 ms = MIN(sc * 3.0f, bh * 0.22f / 8.0f);
        icon_text_draw(mk, bx + (bw - icon_text_width(mk, ms)) * 0.5f, by + bh - 10 * ms, ms, M.right ? 0x60ff60ff : 0xff5040ff);
    }
    snprintf(t, sizeof t, "[GOLD] %d", gold);
    icon_text_draw(t, bx + bw - icon_text_width(t, sc) - 4 * sc, by + 3 * sc, sc, 0xF2CD37ff);
    key_text(t, sizeof t, sw < 640 ? "{MOVE} [LEFT][RIGHT] PICK  {X} [OK] ANSWER  {Y} [BACK] BACK" : "{MOVE} [LEFT][RIGHT] PICK   {X} [OK] ANSWER   {Y} [BACK] BACK");
    f32 hs = MIN(sc, (W - 12 * sc) / MAX(1.0f, icon_text_width(t, 1.0f)));
    icon_text_draw(t, (W - icon_text_width(t, hs)) * 0.5f, sh - keys_h + 2 * sc, hs, 0xd0d0d0ff);
}
