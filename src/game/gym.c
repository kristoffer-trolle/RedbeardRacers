/* PIRATFITNESS: the two rhythm games (see gym.h) */
#include "gym.h"
#include "combat.h"
#include "icons.h"
#include "keys.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GYM_NEAR 5.5f /* (18-12 v2: a wide area - the treadmill was hard to hit) */
#define MAX_NOTES 48
#define WIN_GOOD 0.32f  /* a press this close (s) to an arrow hits it */
#define WIN_PERFECT 0.13f
#define EFFECT_T (60.0f * 60.0f) /* it wears off an hour after the last set */
#define FADE_T 20.0f    /* then shrinks back over this long */
#define RESULT_T 3.0f   /* the result shows this long */
#define ARM_MAX 1.3f    /* arms up to 2.3 x thicker at full strength (never bigger than his body) */
#define LEG_MAX 0.5f    /* legs up to 1.5 x */

typedef struct { f32 t; int up, state; } Note; /* state: 0 coming, 1 hit, 2 missed */

static Model *g_bar[4]; /* the barbell with 1..4 plates a side (more the stronger he is) */
static struct {
    int act;            /* GYM_* playing, -1: none */
    f32 t, beat, lead;  /* time in the set; seconds between arrows; how long one takes along the track */
    Note n[MAX_NOTES];
    int nn, hits, perfect, streak, need;
    f32 flash[2], flash_ok[2]; /* the ring of each row lights up (hit: green, miss: red) */
    f32 res_t; int result; /* > 0: the result shows (1: stronger, 0: try again) */
    f32 lift, lift_to;  /* the barbell: 0 squat / at the chest .. 1 over his head */
    f32 phase, phase_to; /* running: his legs' step */
    int stick;          /* the stick's last direction (-1, 0, 1): a press is a change */
    f32 str, spd, str_t, spd_t; /* the effects (0..1) and how long before they wear off */
} G = {.act = -1};
static u32 g_pow_tex; /* the comic burst (a yellow star with a red rim) */
static f32 g_pow_t, g_pow_x, g_pow_y, g_pow_r;

static Model *bar_model(Arena *a, int plates) {
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 4.0f)) return NULL;
    const u32 BAR = 0xC8C8CC, PL = 0x1c1c20, RIM = 0xC81E1E;
    mb_box(&mb, v3(-3.0f, -0.09f, -0.09f), v3(3.0f, 0.09f, 0.09f), BAR);
    for (int s = -1; s <= 1; s += 2)
        for (int k = 0; k < plates; k++) {
            f32 x = s * (2.05f + k * 0.28f), r = 0.72f - k * 0.07f;
            mb_box(&mb, v3(x - 0.12f, -r, -r), v3(x + 0.12f, r, r), k == 0 ? RIM : PL);
            mb_box(&mb, v3(x - 0.13f, -r * 0.6f, -r * 0.6f), v3(x + 0.13f, r * 0.6f, r * 0.6f), 0x34343a);
        }
    return mb_finish(&mb, "barbell");
}

void gym_init(Arena *a) {
    G.act = -1;
    if (g_bar[0]) return;
    { /* the POW! burst: a 12-spiked star, yellow with a red rim */
        static u8 px[64 * 64 * 4];
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++) {
                f32 dx = (x - 31.5f) / 32.0f, dy = (y - 31.5f) / 32.0f, d = sqrtf(dx * dx + dy * dy), an = atan2f(dy, dx);
                f32 sp = fabsf(fmodf(an * 12.0f / 6.2832f + 100.0f, 1.0f) - 0.5f) * 2.0f; /* 1 at a spike, 0 between */
                f32 edge = 0.62f + 0.36f * sp;
                u8 *q = px + (y * 64 + x) * 4;
                int in = d < edge, core = d < edge - 0.12f;
                q[0] = in ? 255 : 0, q[1] = core ? 225 : in ? 40 : 0, q[2] = core ? 40 : in ? 20 : 0, q[3] = in ? 255 : 0;
            }
        g_pow_tex = r_texture_create_rgba(64, 64, px);
    }
    for (int i = 0; i < 4; i++) g_bar[i] = bar_model(a, i + 1);
}

int gym_near(const World *w, Vec3 hero) {
    if (!w->gym_on || G.act >= 0) return -1;
    for (int k = 0; k < 2; k++) {
        Vec3 d = v3_sub(w->gym_at[k], hero);
        if (d.x * d.x + d.z * d.z < GYM_NEAR * GYM_NEAR && fabsf(d.y) < 3.0f) return k;
    }
    return -1;
}

int gym_active(void) { return G.act >= 0; }
f32 gym_strength(void) { return G.str; }
f32 gym_speed(void) { return G.spd; }

void gym_start(Play *p, Actor *hero, int k) {
    if (k < 0 || k > 1 || !p->w->gym_on) return;
    G.act = k, G.t = 0, G.hits = G.perfect = G.streak = 0, G.res_t = 0, G.result = 0;
    G.flash[0] = G.flash[1] = 0, G.lift = G.lift_to = 0, G.phase = G.phase_to = hero->walk_phase, G.stick = 0;
    /* the arrows: up, down, up, down ... on the beat - lifting slow, running fast - a little faster the stronger he is */
    G.beat = k == GYM_LIFT ? 0.9f - 0.1f * G.str : 0.6f - 0.06f * G.spd; /* 18-12: shorter, easier sets */
    G.lead = k == GYM_LIFT ? 2.4f : 1.9f;
    G.nn = k == GYM_LIFT ? 8 : 12;
    for (int i = 0; i < G.nn; i++) G.n[i] = (Note){2.0f + i * G.beat, !(i & 1), 0};
    G.need = (G.nn + 1) / 2; /* (half) */
    hero->pos = p->w->gym_at[k];
    hero->yaw = atan2f(-p->w->gym_dir[k].z, p->w->gym_dir[k].x);
    p->cmb->in_menu = 1;
    if (TESTENV("BRW_LOGGYM")) LOG("gym: %s, %d arrows every %.2f s", k == GYM_LIFT ? "lift" : "run", G.nn, G.beat);
}

static void finish(Play *p, Actor *hero) {
    hero->sit = 0, hero->hold2 = 0, hero->cheer = 0, hero->punch = 0;
    if (G.act >= 0) hero->pos = v3_sub(p->w->gym_at[G.act], v3_scale(p->w->gym_dir[G.act], G.act == GYM_RUN ? 4.2f : -2.5f)); /* (a step off) */
    if (G.act == GYM_RUN) hero->pos.y = p->w->gym_at[GYM_LIFT].y;
    G.act = -1;
    p->cmb->in_menu = 0;
}

static void judge(Play *p, int up) { /* a press: the nearest coming arrow of that kind within reach is hit */
    int best = -1;
    f32 bd = WIN_GOOD;
    for (int i = 0; i < G.nn; i++)
        if (G.n[i].state == 0 && G.n[i].up == up && fabsf(G.n[i].t - G.t) < bd) bd = fabsf(G.n[i].t - G.t), best = i;
    int row = up ? 0 : 1;
    if (best < 0) return; /* (a press with no arrow there: nothing happens - no telling off) */
    G.n[best].state = 1;
    G.hits++, G.streak++;
    if (bd < WIN_PERFECT) G.perfect++;
    G.flash[row] = 0.25f, G.flash_ok[row] = 1;
    if (G.act == GYM_LIFT) G.lift_to = up ? 1.0f : 0.0f;
    else G.phase_to += 3.14159265f; /* (one step a hit) */
    Sfx *X = p->sfx;
    if (X->confirm) snd_play(X->confirm, 0.35f, up ? 1.25f : 1.0f, 0, 0);
    if (G.act == GYM_LIFT && up && X->punch) snd_play(X->punch, 0.5f, 0.7f, 0, 0); /* (the bar's thump up) */
}

void gym_input(Play *p, Input *in, f32 dt) {
    (void)dt;
    if (G.act < 0) return;
    if (in->pressed & BTN_Y) G.res_t = 1e-3f, G.result = -1; /* (stop: no result) */
    if (G.res_t <= 0) {
        f32 y = in->ly;
        int s = y > 0.5f ? 1 : y < -0.5f ? -1 : 0;
        if (in->pressed & BTN_UP) s = 1, G.stick = 0;
        if (in->pressed & BTN_DOWN) s = -1, G.stick = 0;
        if (s != 0 && s != G.stick) judge(p, s > 0);
        G.stick = s;
        if (TESTENV("BRW_GYM_AUTO")) /* (test: hits every arrow on time) */
            for (int i = 0; i < G.nn; i++)
                if (G.n[i].state == 0 && G.t >= G.n[i].t) judge(p, G.n[i].up);
    }
    in->lx = in->ly = in->rx = in->ry = 0;
    in->held &= ~(BTN_FIRE | BTN_A | BTN_B | BTN_X | BTN_UP | BTN_DOWN);
    in->pressed = 0;
}

static void say(Play *p, int good) {
    Sfx *X = p->sfx;
    if (good) {
        if (X->narr > 1 && X->arr[1]) snd_play(X->arr[1], 2.0f, 1.0f, 0, 0); /* "ARRRGH!" */
        if (X->coin) snd_play(X->coin, 0.8f, 1.0f, 0, 0);
    } else if (X->cancel) snd_play(X->cancel, 0.8f, 1.0f, 0, 0);
}

static void pose(const World *w, Actor *hero, f32 dt) {
    int k = G.act;
    Vec3 d = w->gym_dir[k];
    hero->pos = w->gym_at[k];
    hero->yaw = atan2f(-d.z, d.x);
    hero->vel = v3(0, 0, 0);
    hero->on_ground = 1;
    hero->sit = 0, hero->hold2 = 0, hero->punch = 0, hero->aim = 0, hero->cheer = 0, hero->dance = 0;
    if (k == GYM_LIFT) {
        G.lift += (G.lift_to - G.lift) * MIN(1.0f, dt * 9.0f);
        hero->speed = 0;
        if (G.lift < 0.5f) { /* squatting, the bar at his chest */
            hero->hold2 = 1.0f;
            hero->sit = 1;
        } else hero->cheer = 1.0f; /* up: the bar over his head */
        actor_animate(hero, dt); /* (time on: the stop-motion takes the new pose at its next step) */
    } else { /* the legs step on the beat: the step goes on as long as he hits */
        f32 left = G.phase_to - G.phase, step = MIN(left, dt * 11.0f);
        hero->speed = left > 0.05f ? 22.0f : 0.0f;
        f32 inc = dt * (hero->speed > 0.3f ? MAX(hero->speed * 0.5f, 4.5f) : 0.0f);
        G.phase += step;
        hero->by_phase = 1;
        hero->walk_phase = G.phase - inc; /* (actor_animate adds inc back) */
        actor_animate(hero, dt);
    }
}

void gym_pow(void) {
    if (g_pow_t > 0.2f) return; /* (one at a time) */
    g_pow_t = 0.55f, g_pow_r = 0.9f + 0.5f * G.str;
    g_pow_x = 0.5f + ((rand() & 255) / 255.0f - 0.5f) * 0.16f, g_pow_y = 0.36f + ((rand() & 255) / 255.0f - 0.5f) * 0.08f;
}

void gym_pow_hud(int sw, int sh, f32 sc) {
    if (g_pow_t <= 0 || !g_pow_tex) return;
    f32 k = g_pow_t / 0.55f, grow = k > 0.8f ? (1.0f - k) / 0.2f : 1.0f; /* pops up, holds, fades */
    f32 r = sh * 0.16f * g_pow_r * (0.6f + 0.4f * grow), x = sw * g_pow_x, y = sh * g_pow_y;
    u32 a = (u32)(128 * MIN(1.0f, k * 2.5f)); /* (half see-through: the fight shows behind it) */
    r_quad2d(x - r, y - r, r * 2, r * 2, g_pow_tex, 0, 0, 1, 1, 0xffffff00 | a);
    const char *t = "POW!";
    f32 ts = r / 18.0f, tw = icon_text_width(t, ts);
    font_draw(t, x - tw * 0.5f, y - 6 * ts, ts, 0xd01010u << 8 | MIN(255u, a * 3 / 2)); /* (no shadow: it would show through the letters) */
    (void)sc;
}

void gym_update(Play *p, Actor *hero, f32 dt) {
    if (g_pow_t > 0) g_pow_t -= dt;
    /* the effects wear off (an hour after the last set, then over 20 s) */
    if (G.str_t > 0) G.str_t -= dt; else if (G.str > 0) G.str = MAX(0.0f, G.str - dt / FADE_T);
    if (G.spd_t > 0) G.spd_t -= dt; else if (G.spd > 0) G.spd = MAX(0.0f, G.spd - dt / FADE_T);
    if (TESTENV("BRW_GYM_STR") && G.str_t <= 0) G.str = (f32)atof(TESTENV("BRW_GYM_STR")), G.spd = G.str, G.str_t = G.spd_t = EFFECT_T; /* (test) */
    hero->arm_k = G.str > 0.001f ? 1.0f + ARM_MAX * G.str : 0.0f;
    hero->leg_k = G.spd > 0.001f ? 1.0f + LEG_MAX * G.spd : 0.0f;
    if (G.act < 0) return;
    const World *w = p->w;
    p->cmb->in_menu = 1;
    if (dt > 1e5f) { finish(p, hero); return; }
    if (G.res_t > 0) {
        if (G.result < 0 || (G.res_t += dt) > RESULT_T) { finish(p, hero); return; }
        if (G.act == GYM_LIFT) G.lift_to = G.result ? 1.0f : 0.0f; /* (stronger: the bar up high and held there) */
        pose(w, hero, dt);
        return;
    }
    G.t += dt;
    for (int r = 0; r < 2; r++) G.flash[r] = MAX(0.0f, G.flash[r] - dt);
    for (int i = 0; i < G.nn; i++)
        if (G.n[i].state == 0 && G.t - G.n[i].t > WIN_GOOD) {
            G.n[i].state = 2, G.streak = 0;
            G.flash[G.n[i].up ? 0 : 1] = 0.25f, G.flash_ok[G.n[i].up ? 0 : 1] = 0;
        }
    if (G.t > G.n[G.nn - 1].t + 0.8f) { /* the set is over */
        G.result = G.hits >= G.need;
        G.res_t = 1e-3f;
        if (G.result) { /* stronger - each set adds less than the last: up towards a top */
            f32 gain = 0.5f * (G.perfect == G.nn ? 1.3f : 1.0f); /* (a big jump from the first set: one-shot punches straight away) */
            f32 *v = G.act == GYM_LIFT ? &G.str : &G.spd;
            *v = MIN(1.0f, *v + (1.0f - *v) * gain);
            if (*v > 0.97f) *v = 1.0f;
            if (G.act == GYM_LIFT) G.str_t = EFFECT_T; else G.spd_t = EFFECT_T;
        }
        say(p, G.result);
        if (TESTENV("BRW_LOGGYM")) LOG("gym: %s set over - %d of %d hit (%d perfect, need %d): %s, strength %.2f, speed %.2f", G.act == GYM_LIFT ? "lift" : "run",
                                      G.hits, G.nn, G.perfect, G.need, G.result ? "stronger" : "try again", G.str, G.spd);
    }
    pose(w, hero, dt);
}

void gym_view(const World *w, Vec3 *eye, Vec3 *target) {
    if (G.act < 0) return;
    Vec3 a = w->gym_at[G.act], d = w->gym_dir[G.act], s = v3(-d.z, 0, d.x);
    if (G.act == GYM_LIFT) { /* in front of him: he is in the middle, the track under him */
        Vec3 o = v3_sub(w->gym_at[GYM_RUN], a); /* (from the room's side: the other way is the wall) */
        f32 sd = o.x * s.x + o.z * s.z > 0 ? 1.0f : -1.0f;
        *eye = v3_add(a, v3(d.x * 8.2f + s.x * sd * 6.5f, 6.8f, d.z * 8.2f + s.z * sd * 6.5f));
        *target = v3_add(a, v3(0, 0.4f, 0));
    } else { /* from behind, a little above: his legs going */
        *eye = v3_add(a, v3(-d.x * 9.0f - s.x * 1.5f, 5.6f, -d.z * 9.0f - s.z * 1.5f));
        *target = v3_add(a, v3(d.x * 0.5f, 0.6f, d.z * 0.5f));
    }
}

void gym_draw3d(const World *w, const Actor *hero) {
    if (!w->gym_on || !g_bar[0]) return;
    int plates = (int)(G.str * 3.0f + 0.5f);
    const Model *m = g_bar[CLAMP(plates, 0, 3)];
    Vec3 d = w->gym_dir[GYM_LIFT], s = v3(-d.z, 0, d.x), c;
    if (G.act == GYM_LIFT && hero) { /* in his hands */
        c = v3_scale(v3_add(actor_hand_s(hero, 0), actor_hand_s(hero, 1)), 0.5f);
    } else { /* on the rack behind the platform */
        if (hero) {
            Vec3 dd = v3_sub(hero->pos, w->gym_at[GYM_LIFT]);
            if (dd.x * dd.x + dd.z * dd.z > 120.0f * 120.0f) return;
        }
        c = v3_add(w->gym_at[GYM_LIFT], v3(-d.x * 2.4f, 3.75f, -d.z * 2.4f));
    }
    Mat4 x = {{s.x, 0, s.z, 0, 0, 1, 0, 0, d.x, 0, d.z, 0, c.x, c.y, c.z, 1}};
    r_draw_model(m, &x);
}

/* a big arrow: a triangle of bars and a stem, pointing up or down */
static void arrow(f32 cx, f32 cy, f32 h, int up, u32 col) {
    f32 hh = h * 0.5f;
    int rows = 6;
    for (int r = 0; r < rows; r++) {
        f32 f = (r + 0.5f) / rows, wd = h * 0.9f * f, rh = hh / rows + 0.5f;
        f32 y = up ? cy - hh + r * hh / rows : cy + hh - (r + 1) * hh / rows;
        r_quad2d(cx - wd * 0.5f, y, wd, rh, 0, 0, 0, 0, 0, col);
    }
    f32 sw = h * 0.32f;
    r_quad2d(cx - sw * 0.5f, up ? cy : cy - hh, sw, hh, 0, 0, 0, 0, 0, col);
}


void gym_hud(int sw, int sh, f32 sc) {
    if (G.act < 0) return;
    char t[96];
    /* the track: two rows at the bottom (up arrows on top, down arrows under), a ring at the left where they must be hit */
    f32 ph = sh * 0.26f, py = sh - ph - 30 * sc, rh = ph * 0.5f, ring = sw * 0.13f, len = sw * 0.82f;
    r_quad2d(0, py - 4 * sc, (f32)sw, ph + 8 * sc, 0, 0, 0, 0, 0, 0x000000b0);
    for (int r = 0; r < 2; r++) {
        f32 y = py + r * rh;
        r_quad2d(ring, y + rh * 0.47f, len, rh * 0.06f, 0, 0, 0, 0, 0, 0xffffff30); /* (the row's line) */
        u32 rc = G.flash[r] > 0 ? (G.flash_ok[r] ? 0x60ff60ff : 0xff4040ff) : 0xf4f4f4c0;
        f32 bs = rh * 0.92f;
        if (G.flash[r] > 0 && G.flash_ok[r]) {
            f32 g = bs * (1.0f + (0.25f - G.flash[r]) * 2.0f);
            r_quad2d(ring - g * 0.5f, y + rh * 0.5f - g * 0.5f, g, g, 0, 0, 0, 0, 0, 0x60ff6050);
        }
        ui_frame2d(ring - bs * 0.5f, y + rh * 0.5f - bs * 0.5f, bs, bs, 4 * sc, rc);
        arrow(ring, y + rh * 0.5f, bs * 0.6f, r == 0, 0xffffff40); /* (a faint arrow in the ring: which way) */
    }
    for (int i = 0; i < G.nn; i++) { /* the arrows sliding in from the right */
        const Note *n = &G.n[i];
        f32 dtn = n->t - G.t;
        if (dtn > G.lead || n->state == 1 || dtn < -0.6f) continue;
        f32 x = ring + dtn / G.lead * len, y = py + (n->up ? 0 : rh) + rh * 0.5f, bs = rh * 0.8f;
        u32 bg = n->state == 2 ? 0x505050e0 : n->up ? 0x30b040ff : 0x2a70e8ff;
        r_quad2d(x - bs * 0.5f, y - bs * 0.5f, bs, bs, 0, 0, 0, 0, 0, bg);
        ui_frame2d(x - bs * 0.5f, y - bs * 0.5f, bs, bs, 2 * sc, 0x101010ff);
        arrow(x, y, bs * 0.62f, n->up, n->state == 2 ? 0x909090ff : 0xffffffff);
    }
    /* above the track: the strength bar filling with the hits (a gold star at the mark where it is enough) */
    f32 bw = sw * 0.5f, bx = (sw - bw) * 0.5f, by = py - 22 * sc, bh = 10 * sc;
    snprintf(t, sizeof t, G.act == GYM_LIFT ? "[FIST]" : "[LEGS]");
    icon_text_draw(t, bx - icon_text_width(t, sc * 1.4f) - 6 * sc, by - 2 * sc, sc * 1.4f, 0xffffffff);
    r_quad2d(bx - 2 * sc, by - 2 * sc, bw + 4 * sc, bh + 4 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    f32 f = MIN(1.0f, (f32)G.hits / (f32)G.nn), need = (f32)G.need / (f32)G.nn;
    r_quad2d(bx, by, bw * f, bh, 0, 0, 0, 0, 0, G.hits >= G.need ? 0xF2CD37ff : 0xe06030ff);
    r_quad2d(bx + bw * need - sc, by - 3 * sc, 2 * sc, bh + 6 * sc, 0, 0, 0, 0, 0, 0xffffffff);
    icon_text_draw("[STAR]", bx + bw + 6 * sc, by - 2 * sc, sc * 1.4f, 0xffffffff);
    if (G.streak >= 3 && G.res_t <= 0) { /* the run of hits */
        snprintf(t, sizeof t, "[FIRE] %d", G.streak);
        icon_text_draw(t, ring - rh * 0.5f, py - 22 * sc, sc * 1.4f, 0xffd040ff);
    }
    if (G.res_t > 0 && G.result >= 0) { /* the result, big in the middle */
        const char *m = G.result ? (G.act == GYM_LIFT ? "[FIST][UP] STRONGER!" : "[LEGS][UP] FASTER!") : "[X] TRY AGAIN";
        f32 ms = sc * 3.0f, mw = icon_text_width(m, ms);
        r_quad2d((sw - mw) * 0.5f - 10 * sc, sh * 0.2f - 8 * sc, mw + 20 * sc, 14 * ms, 0, 0, 0, 0, 0, 0x000000b0);
        icon_text_draw(m, (sw - mw) * 0.5f, sh * 0.2f, ms, G.result ? 0x60ff60ff : 0xff6050ff);
    }
    key_text(t, sizeof t, "{MOVE} [UP][DOWN] TO THE BEAT   {Y} [BACK] STOP");
    f32 hs = MIN(sc, (sw - 12 * sc) / MAX(1.0f, icon_text_width(t, 1.0f)));
    icon_text_draw(t, (sw - icon_text_width(t, hs)) * 0.5f, sh - 22 * sc, hs, 0xd0d0d0ff);
}

void gym_status(f32 x, f32 y, f32 sc) {
    f32 bw = 40 * sc, bh = 4 * sc;
    for (int k = 0; k < 2; k++) {
        f32 v = k ? G.spd : G.str;
        if (v < 0.005f) continue;
        icon_text_draw(k ? "[LEGS]" : "[FIST]", x - 13 * sc, y - 2 * sc, sc * 0.8f, 0xffffffff);
        r_quad2d(x - sc, y + 2 * sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000a0);
        r_quad2d(x, y + 3 * sc, bw * v, bh, 0, 0, 0, 0, 0, (k ? G.spd_t : G.str_t) > 0 ? 0xe06030ff : 0x906050ff);
        y += 11 * sc;
    }
}
