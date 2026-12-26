/* The public toilet - see toilet.h */
#include "toilet.h"
#include "combat.h"
#include "actor.h"
#include "peds.h"
#include "dragon.h"
#include "zombie.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define WC_NEAR 3.2f
typedef struct { f32 x, y; } Vec2;
static Vec2 v2(f32 x, f32 y) { Vec2 r = {x, y}; return r; }
#define NSPLAT 40
#define NCLOUD 8
static const f32 k_dur[4] = {5.0f, 7.5f, 6.5f, 8.0f}; /* how long each takes */

static Model *g_drop, *g_splat, *g_cloud, *g_wdrop; /* a yellow drop, a flat yellow splash, a green puff, a water drop */
static Sound *g_water;
static struct {
    int act;          /* WC_* playing, -1: none */
    int wc;           /* in which toilet (World.wc) */
    f32 t;
    int ch;           /* the running water / the stream's sound */
    int said, farted, flushed, off;
    Vec2 aim, aim_to; /* the stream's spot on the wall (across, up from its middle) and where it goes next */
    f32 aim_t, splat_t;
    Vec3 splat[NSPLAT]; f32 splat_s[NSPLAT]; int nsplat, splat_at;
    Vec3 cloud[NCLOUD]; f32 cloud_t[NCLOUD];
    u32 rng;
    int pee;          /* WC_URINAL / WC_GRAVE: what the splashes are on */
    f32 gy;           /* the ground in front of the grave, over its stone's foot */
    int risen;
} T = {.act = -1, .ch = -1, .pee = WC_URINAL};

/* the place's own: where he stands, which way he faces, the middle of what he hits */
#define GRAVE_OFF 5.2f /* (in front of the earth over it) */
static Vec3 wc_at(const World *w, int k) { return k == WC_GRAVE ? v3_add(w->grave[T.wc], v3(0, T.gy, -GRAVE_OFF)) : w->wc[T.wc].at[k]; }
static Vec3 wc_dir(const World *w, int k) { return k == WC_GRAVE ? v3(0, 0, 1) : w->wc[T.wc].dir[k]; }
static Vec3 wc_wall(const World *w) { return T.pee == WC_GRAVE ? v3_add(w->grave[T.wc], v3(0, 1.75f, -0.42f)) : w->wc[T.wc].wall; }
static Vec3 pee_dir(const World *w) { return wc_dir(w, T.pee); }

static f32 trnd(void) { /* (its own little sequence: the shared one stays as the tests know it) */
    T.rng = T.rng * 1664525u + 1013904223u;
    return (f32)(T.rng >> 8) / 16777216.0f;
}

void toilet_init(Arena *a) {
    T.act = -1, T.ch = -1, T.nsplat = 0, T.splat_at = 0, T.rng = 0x5eed1234u;
    if (g_drop) return;
    MeshBuilder mb;
    if (mb_begin(&mb, a, 1.0f)) { mb_box(&mb, v3(-0.5f, -0.5f, -0.5f), v3(0.5f, 0.5f, 0.5f), 0xF2D83A); g_drop = mb_finish(&mb, "pee drop"); }
    if (mb_begin(&mb, a, 1.0f)) { /* (a blob: a big square and four smaller round it, flat against the wall - z is its thin side) */
        mb_box(&mb, v3(-0.3f, -0.3f, -0.02f), v3(0.3f, 0.3f, 0.02f), 0xE8C830);
        mb_box(&mb, v3(-0.45f, -0.12f, -0.015f), v3(0.45f, 0.12f, 0.015f), 0xE8C830);
        mb_box(&mb, v3(-0.12f, -0.5f, -0.015f), v3(0.12f, 0.45f, 0.015f), 0xD8B828);
        g_splat = mb_finish(&mb, "pee splash");
    }
    if (mb_begin(&mb, a, 1.0f)) { mb_box(&mb, v3(-0.5f, -0.5f, -0.5f), v3(0.5f, 0.5f, 0.5f), 0x8aa03a); g_cloud = mb_finish(&mb, "fart cloud"); }
    if (mb_begin(&mb, a, 1.0f)) { mb_box(&mb, v3(-0.5f, -0.5f, -0.5f), v3(0.5f, 0.5f, 0.5f), 0x8cc8f0); g_wdrop = mb_finish(&mb, "tap water"); }
}

void toilet_init_sound(Arena *a, const char *root) { g_water = snd_load(a, root, "gamedata/racec0r0/watflo.bra"); }

static int nearest_wc(const World *w, Vec3 p) {
    int best = 0;
    for (int i = 1; i < w->nwc; i++) if (v3_dist_xz(w->wc[i].at[0], p) < v3_dist_xz(w->wc[best].at[0], p)) best = i;
    return best;
}
static int nearest_grave(const World *w, Vec3 p) { /* the one he stands in front of, -1: none */
    int best = -1;
    f32 bd = 2.9f * 2.9f;
    for (int i = 0; i < w->ngrave; i++) {
        f32 dx = p.x - w->grave[i].x, dz = p.z - w->grave[i].z + 3.4f, d = dx * dx + dz * dz * 0.8f;
        if (d < bd && fabsf(p.y - w->grave[i].y) < 4.0f) bd = d, best = i;
    }
    return best;
}
int toilet_near(const World *w, Vec3 hero) {
    if (T.act >= 0) return -1;
    if (w->ngrave && v3_dist2_xz(hero, w->cem_c) < 60.0f * 60.0f) return nearest_grave(w, hero) >= 0 ? WC_GRAVE : -1;
    if (!w->nwc) return -1;
    int best = -1, n = nearest_wc(w, hero);
    f32 bd = WC_NEAR * WC_NEAR;
    for (int k = 0; k < 3; k++) {
        Vec3 d = v3_sub(w->wc[n].at[k], hero);
        if (k == WC_TOILET) d = v3_add(d, v3_scale(w->wc[n].dir[k], 1.6f)); /* (the toilet: stand in front of the seat) */
        f32 d2 = d.x * d.x + d.z * d.z;
        if (d2 < bd && fabsf(d.y) < 4.0f) bd = d2, best = k;
    }
    return best;
}

int toilet_active(void) { return T.act >= 0; }

static void stop_sound(void) {
    if (T.ch >= 0) snd_stop(T.ch);
    T.ch = -1;
}

static void place(const World *w, Actor *hero) { /* where he is while it plays */
    int k = T.act;
    Vec3 d = wc_dir(w, k);
    hero->pos = wc_at(w, k);
    if (k == WC_TOILET && T.t < 0.7f) hero->pos = v3_add(hero->pos, v3_scale(d, 1.6f)); /* (first in front of it, then sits down) */
    hero->yaw = atan2f(-d.z, d.x);
    hero->vel = v3(0, 0, 0);
    hero->speed = 0;
    hero->on_ground = 1;
}

static void finish(Play *p, Actor *hero) {
    const World *w = p->w;
    int k = T.act;
    stop_sound();
    hero->sit = 0, hero->hold2 = 0, hero->punch = 0, hero->leg_tint = 0;
    if (k >= 0) {
        hero->pos = v3_add(wc_at(w, k), v3_scale(wc_dir(w, k), k == WC_TOILET ? 2.4f : k == WC_GRAVE ? -2.0f : -0.6f)); /* (a step back) */
        if (k == WC_TOILET) hero->pos.y = w->wc[T.wc].at[WC_URINAL].y;
    }
    T.act = -1;
    p->cmb->in_menu = 0;
}

void toilet_start(Play *p, Actor *hero, int k) {
    if (k < 0 || k > WC_GRAVE || (k == WC_GRAVE ? !p->w->ngrave : !p->w->nwc)) return;
    int wc = k == WC_GRAVE ? nearest_grave(p->w, hero->pos) : nearest_wc(p->w, hero->pos);
    if (wc < 0) return;
    int pee = k == WC_GRAVE ? WC_GRAVE : WC_URINAL;
    if (wc != T.wc || pee != T.pee) T.nsplat = 0, T.splat_at = 0; /* (the splashes are on the other one's wall) */
    T.wc = wc, T.pee = pee, T.risen = 0;
    if (k == WC_GRAVE) {
        GroundHit g;
        Vec3 s = p->w->grave[wc];
        T.gy = world_ground(p->w, s.x, s.z - GRAVE_OFF, s.y + 3.0f, &g) && fabsf(g.y - s.y) < 3.0f ? g.y - s.y : 0;
    }
    T.act = k, T.t = 0, T.said = T.farted = T.flushed = T.off = 0;
    T.aim = v2(0, 0), T.aim_to = v2(0, 0), T.aim_t = 0, T.splat_t = 0;
    if (k >= WC_URINAL) T.nsplat = 0, T.splat_at = 0; /* (a clean wall each time) */
    for (int i = 0; i < NCLOUD; i++) T.cloud_t[i] = -1;
    place(p->w, hero);
    p->cmb->in_menu = 1;
    if (TESTENV("BRW_LOGWC")) LOG("toilet: %s", k == WC_SINK ? "sink" : k == WC_TOILET ? "toilet" : k == WC_GRAVE ? "a grave" : "urinal");
}

void toilet_input(Input *in) {
    if (T.act < 0) return;
    if (in->pressed & BTN_Y) T.t = 1e6f; /* (stop: finish() next update) */
    in->lx = in->ly = 0;
    in->held &= ~(BTN_FIRE | BTN_A | BTN_B | BTN_X);
    in->pressed = 0;
}

static void say_argh(Play *p) {
    Sfx *X = p->sfx;
    if (X->narr > 1 && X->arr[1]) snd_play(X->arr[1], 2.0f, 0.95f, 0, 0);       /* "Arrrgh!" */
    else if (X->narr > 0 && X->arr[0]) snd_play(X->arr[0], 2.0f, 0.95f, 0, 0);
}

/* the stream's start: just in front of him at the hips */
static Vec3 crotch(const Actor *hero, Vec3 d) {
    f32 hh = hero->hip_height > 0.5f ? hero->hip_height : 2.0f;
    return v3_add(hero->pos, v3(d.x * 0.55f, hero->sit ? hh * 0.58f + 0.15f : hh * 0.78f, d.z * 0.55f));
}
static Vec3 wall_spot(const World *w, Vec2 a) {
    Vec3 d = pee_dir(w), r = v3(-d.z, 0, d.x);
    return v3_add(wc_wall(w), v3(r.x * a.x, a.y, r.z * a.x));
}

void toilet_update(Play *p, Actor *hero, f32 dt) {
    if (T.act < 0) return;
    const World *w = p->w;
    int k = T.act;
    T.t += dt;
    p->cmb->in_menu = 1;
    if (T.t >= k_dur[k]) { finish(p, hero); return; }
    place(w, hero);
    f32 t = T.t, end = k_dur[k];
    hero->sit = 0, hero->hold2 = 0, hero->punch = 0, hero->aim = 0, hero->cheer = 0;
    if (k == WC_SINK) { /* both hands in the basin, rubbing (in stop-motion steps) */
        hero->hold2 = 0.9f;
        hero->punch = 0.5f + 0.5f * sinf(t * 11.0f);
        if (t > 0.3f && t < end - 0.5f && T.ch < 0 && g_water) T.ch = snd_play(g_water, 0.55f, 1.25f, 0, 1);
        if (t >= end - 0.5f) stop_sound();
    } else if (k == WC_TOILET) {
        if (t >= 0.7f) {
            hero->sit = 1;
            hero->leg_tint = 0xF2CD37; /* (the trousers down: bare yellow legs) */
        }
        if (t >= 2.6f && !T.farted) { /* a BIG fart, a green cloud from under him */
            T.farted = 1;
            if (dragon_fart()) snd_play(dragon_fart(), 2.6f, 1.0f, 0, 0); /* (the big meme fart, as it is) */
            p->cmb->shake = MAX(p->cmb->shake, 0.6f);
            for (int i = 0; i < NCLOUD; i++) {
                T.cloud[i] = v3_add(hero->pos, v3((trnd() - 0.5f) * 1.6f, 0.4f + trnd() * 0.6f, (trnd() - 0.5f) * 1.6f));
                T.cloud_t[i] = trnd() * 0.3f;
            }
        }
        if (t >= 4.6f && !T.said) { T.said = 1; say_argh(p); }
        if (t >= end - 1.6f && !T.flushed) { /* he gets up, the flush */
            T.flushed = 1;
            if (g_water) T.ch = snd_play(g_water, 0.9f, 0.6f, 0, 0);
        }
        if (t >= end - 1.4f) hero->sit = 0, hero->leg_tint = 0, hero->pos = v3_add(w->wc[T.wc].at[k], v3_scale(w->wc[T.wc].dir[k], 1.2f)), hero->pos.y = w->wc[T.wc].at[WC_URINAL].y;
        for (int i = 0; i < NCLOUD; i++)
            if (T.cloud_t[i] >= 0) T.cloud_t[i] += dt, T.cloud[i].y += dt * 0.7f;
    } else { /* the urinal: the stream wanders over the wall */
        f32 stop = k == WC_GRAVE ? 3.0f : 1.5f;
        int on = t > 0.6f && t < end - stop;
        if (on) {
            if ((T.aim_t -= dt) <= 0) {
                T.aim_t = 0.15f + trnd() * 0.35f;
                T.aim_to = v2((trnd() - 0.5f) * 9.0f, -2.6f + trnd() * 5.8f); /* (all over: the urinal is 2 wide) */
                if (k == WC_GRAVE) T.aim_to = v2((trnd() - 0.5f) * 2.0f * w->grave_hw[T.wc], -1.1f + trnd() * 1.9f); /* (all over the stone) */
            }
            f32 kk = MIN(1.0f, dt * 7.0f);
            T.aim.x += (T.aim_to.x - T.aim.x) * kk, T.aim.y += (T.aim_to.y - T.aim.y) * kk;
            if ((T.splat_t -= dt) <= 0) { /* a splash where it hits */
                T.splat_t = 0.07f;
                T.splat[T.splat_at] = wall_spot(w, v2(T.aim.x + (trnd() - 0.5f) * 0.3f, T.aim.y + (trnd() - 0.5f) * 0.3f));
                T.splat_s[T.splat_at] = 0.6f + trnd() * 0.7f;
                T.splat_at = (T.splat_at + 1) % NSPLAT;
                if (T.nsplat < NSPLAT) T.nsplat++;
            }
            if (T.ch < 0 && g_water) T.ch = snd_play(g_water, 0.6f, 1.9f, 0, 1);
        } else if (t >= end - stop) stop_sound();
        if (k == WC_GRAVE && t >= end - 2.7f && !T.risen) { /* ... and somebody down there has had enough */
            T.risen = 1;
            zombie_rise(p, v3_add(w->grave[T.wc], v3(0, 0.3f, -2.4f)), 1.5707963f);
            p->cmb->shake = MAX(p->cmb->shake, 0.4f);
        }
        if (t >= end - 1.2f && !T.said) { T.said = 1; say_argh(p); }
    }
    actor_animate(hero, 0.0f); /* (the game set his arms / legs for walking before this: the pose again with ours) */
}

void toilet_view(const World *w, Vec3 *eye, Vec3 *target) {
    if (T.act < 0) return;
    int k = T.act;
    Vec3 a = wc_at(w, k), d = wc_dir(w, k), s = v3(-d.z, 0, d.x);
    if (k == WC_SINK) { /* from behind his shoulder, a little to the side: the hands in the basin */
        *eye = v3_add(a, v3(-d.x * 4.8f + s.x * 3.2f, 5.2f, -d.z * 4.8f + s.z * 3.2f));
        *target = v3_add(a, v3(d.x * 1.4f, 3.0f, d.z * 1.4f));
    } else if (k == WC_TOILET) { /* in front of him, at his height */
        *eye = v3_add(a, v3(d.x * 6.6f + s.x * 0.8f, 3.2f, d.z * 6.6f + s.z * 0.8f));
        *target = v3_add(a, v3(0, 2.0f, 0));
    } else { /* from behind: him and the wall */
        *eye = v3_add(a, v3(-d.x * 4.0f + s.x * 4.6f, 4.4f, -d.z * 4.0f + s.z * 4.6f));
        *target = v3_add(wc_wall(w), v3(-d.x * 1.2f, -0.6f, -d.z * 1.2f));
    }
}

static void draw_cube(const Model *m, Vec3 p, f32 sc) {
    if (!m) return;
    Mat4 x = {{sc, 0, 0, 0, 0, sc, 0, 0, 0, 0, sc, 0, p.x, p.y, p.z, 1}};
    r_draw_model(m, &x);
}

void toilet_draw3d(const World *w, const Actor *hero) {
    if (!w->nwc && !w->ngrave) return;
    if (T.nsplat > 0 && g_splat && hero) { /* the splashes on the wall (they stay till the next time) */
        Vec3 dd = v3_sub(hero->pos, wc_wall(w));
        if (dd.x * dd.x + dd.z * dd.z < 60.0f * 60.0f) {
            Vec3 d = pee_dir(w), r = v3(-d.z, 0, d.x);
            for (int i = 0; i < T.nsplat; i++) {
                f32 s = T.splat_s[i];
                Vec3 p = v3_sub(T.splat[i], v3_scale(d, 0.03f + 0.002f * (f32)i)); /* (each a hair in front of the last) */
                Mat4 m = {{r.x * s, 0, r.z * s, 0, 0, s, 0, 0, d.x, 0, d.z, 0, p.x, p.y, p.z, 1}};
                r_draw_model(g_splat, &m);
            }
        }
    }
    if (T.act < 0 || !hero) return;
    int k = T.act;
    f32 t = T.t, end = k_dur[k];
    Vec3 d = wc_dir(w, k);
    if (k == WC_SINK && t > 0.3f && t < end - 0.5f && g_wdrop) { /* the tap runs */
        Vec3 tap = v3_add(w->wc[T.wc].at[k], v3(d.x * 2.4f, 3.35f, d.z * 2.4f));
        for (int i = 0; i < 6; i++) {
            f32 f = fmodf((f32)i / 6.0f + t * 3.0f, 1.0f);
            draw_cube(g_wdrop, v3_add(tap, v3(0, -f * 0.55f, 0)), 0.14f);
        }
    }
    if (k == WC_TOILET)
        for (int i = 0; i < NCLOUD; i++)
            if (T.cloud_t[i] >= 0 && T.cloud_t[i] < 2.2f) {
                f32 a = T.cloud_t[i], s = 0.4f + a * 1.1f;
                if (a > 1.6f) s *= (2.2f - a) / 0.6f; /* (thins out) */
                draw_cube(g_cloud, T.cloud[i], s);
            }
    if (k >= WC_URINAL && t > 0.6f && t < end - (k == WC_GRAVE ? 3.0f : 1.5f) && g_drop) { /* the stream: an arc of drops flowing to the spot */
        Vec3 a = crotch(hero, d), b = wall_spot(w, T.aim), c = v3_add(v3_scale(v3_add(a, b), 0.5f), v3(0, 0.9f, 0));
        for (int i = 0; i < 22; i++) {
            f32 f = fmodf((f32)i / 22.0f + t * 2.2f, 1.0f), g = 1.0f - f;
            Vec3 q = v3_add(v3_add(v3_scale(a, g * g), v3_scale(c, 2.0f * f * g)), v3_scale(b, f * f));
            draw_cube(g_drop, q, 0.24f);
        }
    }
}

/* ---- the people from the street ---- */
static const f32 k_npc_dur[3] = {4.5f, 8.0f, 6.0f};
int toilet_used(int wc) { return T.act >= 0 && T.act < WC_GRAVE && T.wc == wc ? T.act : -1; }
Vec3 toilet_npc_stand(const World *w, int wc, int k) {
    Vec3 at = w->wc[wc].at[k];
    if (k == WC_TOILET) at = v3_add(at, v3_scale(w->wc[wc].dir[k], 3.4f)), at.y = w->wc[wc].at[WC_URINAL].y; /* (out of the stall, straight in front of it) */
    return at;
}
int toilet_npc(Play *p, Actor *a, int wc, int k, f32 *t, int *ch, f32 dt) {
    const World *w = p->w;
    Vec3 d = w->wc[wc].dir[k], at = w->wc[wc].at[k];
    f32 t0 = *t, t1 = *t = t0 + dt, end = k_npc_dur[k], v = 1.0f - sqrtf(v3_dist2_xz(at, p->me)) / 45.0f;
    int quiet = t1 >= end || (k != WC_TOILET && t1 >= end - 0.8f);
    if (*ch >= 0 && (quiet || !snd_playing(*ch))) { if (quiet) snd_stop(*ch); *ch = -1; }
    a->sit = 0, a->leg_tint = 0, a->hold2 = 0, a->punch = 0;
    if (t1 >= end) {
        if (k == WC_TOILET) a->pos = toilet_npc_stand(w, wc, k);
        return 0;
    }
    int up = k == WC_TOILET && (t1 < 0.6f || t1 > end - 1.3f); /* (standing in front of it) */
    a->pos = k == WC_TOILET && up ? v3_add(at, v3_scale(d, 1.6f)) : at;
    if (up) a->pos.y = w->wc[wc].at[WC_URINAL].y;
    a->yaw = atan2f(-d.z, d.x), a->vel = v3(0, 0, 0), a->speed = 0, a->on_ground = 1, a->aim = 0, a->cheer = 0;
#define AT(s) (t0 < (s) && t1 >= (s))
    if (k == WC_SINK) {
        a->hold2 = 0.9f, a->punch = 0.5f + 0.5f * sinf(t1 * 11.0f);
        if (AT(0.3f) && v > 0 && g_water) *ch = snd_play(g_water, 0.5f * v, 1.25f, play_pan_of(p, at), 1);
    } else if (k == WC_TOILET) {
        if (!up) a->sit = 1, a->leg_tint = 0xF2CD37;
        if (AT(3.0f) && v > 0 && dragon_fart()) snd_play(dragon_fart(), 1.6f * v, 1.25f, play_pan_of(p, at), 0);
        if (AT(end - 1.4f) && v > 0 && g_water) snd_play(g_water, 0.8f * v, 0.6f, play_pan_of(p, at), 0);
    } else if (AT(0.6f) && v > 0 && g_water) *ch = snd_play(g_water, 0.5f * v, 1.9f, play_pan_of(p, at), 1);
#undef AT
    if (*ch >= 0) snd_set(*ch, 0.5f * MAX(v, 0.0f), k == WC_SINK ? 1.25f : 1.9f, play_pan_of(p, at));
    actor_animate(a, 0.0f);
    return 1;
}
void toilet_npc_draw(const World *w, const Actor *a, int wc, int k, f32 t) {
    if (t <= 0.6f || t >= k_npc_dur[k] - 0.8f) return;
    Vec3 d = w->wc[wc].dir[k];
    if (k == WC_TOILET) { /* the green puffs */
        if (t < 3.0f || t > 5.2f) return;
        for (int i = 0; i < 4; i++) {
            f32 u = (t - 3.0f) / 2.2f;
            draw_cube(g_cloud, v3_add(a->pos, v3(0.9f * sinf(i * 1.7f), 0.5f + u * 2.4f + 0.2f * i, 0.9f * cosf(i * 1.7f))), (0.35f + u) * (u > 0.7f ? (1.0f - u) / 0.3f : 1.0f));
        }
        return;
    }
    Vec3 s = k == WC_SINK ? v3_add(w->wc[wc].at[k], v3(d.x * 2.4f, 3.35f, d.z * 2.4f)) : crotch(a, d);
    Vec3 e = k == WC_SINK ? v3_add(s, v3(0, -0.55f, 0)) : v3_add(w->wc[wc].at[k], v3(d.x * 2.0f, 2.5f, d.z * 2.0f));
    int n = k == WC_SINK ? 4 : 8;
    for (int i = 0; i < n; i++) {
        f32 f = fmodf((f32)i / (f32)n + t * 2.4f, 1.0f);
        Vec3 q = v3_add(v3_lerp(s, e, f), v3(0, k == WC_SINK ? 0.0f : 0.9f * f * (1.0f - f), 0));
        draw_cube(k == WC_SINK ? g_wdrop : g_drop, q, k == WC_SINK ? 0.14f : 0.2f);
    }
}

static Vec3 wc_local(const Mat4 *x, Vec3 p) { /* world -> the toilet's frame (a turn + a move) */
    Vec3 d = v3(p.x - x->m[12], p.y - x->m[13], p.z - x->m[14]);
    return v3(d.x * x->m[0] + d.y * x->m[1] + d.z * x->m[2], d.x * x->m[4] + d.y * x->m[5] + d.z * x->m[6], d.x * x->m[8] + d.y * x->m[9] + d.z * x->m[10]);
}
#define SCARE_LOOK 20.0f /* seconds of looking into the mirror (20) */
#define SCARE_T 3.2f     /* the flicker: Basil is in the mirror while it lasts */
static f32 g_look, g_scare;
static Actor g_basil;
void toilet_mirror_draw(Play *p, Actor *hero, Vec3 eye, f32 dt) {
    const World *w = p->w;
    if (!w->nwc || !w->wc_room || !w->wc_front || !hero) { g_look = g_scare = 0; return; }
    const f32 X = 14.0f - 0.8f, Z = 10.0f - 0.8f, sx = -X; /* (gen/buildings.c WC_*: the inside; the mirror's face is the left wall's) */
    int n = nearest_wc(w, hero->pos);
    const Mat4 *xf = &w->wc[n].xf;
    Vec3 lh = wc_local(xf, hero->pos), le = wc_local(xf, eye);
    f32 by = w->wc[n].by;
    if (fabsf(lh.x) > X || fabsf(lh.z) > Z || lh.y < by - 2.0f || lh.y > by + 10.0f || fabsf(le.x) > X || fabsf(le.z) > Z || le.y < by || le.y > by + 11.8f) {
        g_look = g_scare = 0;
        return;
    }
    { /* the secret: in front of the mirror (within 8 of it, not past its ends), his face to it */
        Vec3 f = wc_local(xf, v3_add(hero->pos, v3(cosf(hero->yaw), 0, -sinf(hero->yaw))));
        f = v3_sub(f, lh);
        int looking = lh.x < sx + 8.0f && fabsf(lh.z) < 5.5f && f.x < -0.6f;
        if (TESTENV("BRW_SCARE")) looking = 1; /* (test) */
        if (g_scare > 0) {
            g_scare -= dt;
            if (g_scare <= 0) g_scare = 0, g_look = 0;
        } else if (looking) {
            g_look += dt;
            if (TESTENV("BRW_SCARE")) g_look = MAX(g_look, SCARE_LOOK - 0.5f); /* (test: at once) */
            if (g_look >= SCARE_LOOK && peds_basil_kind(p->peds)) {
                g_scare = SCARE_T;
                g_basil = *peds_basil_kind(p->peds);
                const Sound *l = p->sfx->laugh[0] ? p->sfx->laugh[0] : p->sfx->owl;
                if (l) snd_play(l, 0.9f, 0.62f, 0, 0); /* (a slow, deep laugh) */
                LOG("toilet: the mirror - Basil!");
            }
        } else g_look = 0;
    }
    Mat4 L = {{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 2.0f * sx, 0, 0, 1}}; /* x -> 2 sx - x */
    const Mat4 *x = xf;
    Mat4 inv = {{x->m[0], x->m[4], x->m[8], 0, x->m[1], x->m[5], x->m[9], 0, x->m[2], x->m[6], x->m[10], 0, 0, 0, 0, 1}};
    Vec3 t = wc_local(x, v3(0, 0, 0));
    inv.m[12] = t.x, inv.m[13] = t.y, inv.m[14] = t.z;
    Mat4 xl = m4_mul(x, &L), mw = m4_mul(&xl, &inv);
    r_depth_near(2);
    Mat4 up = m4_identity(); /* (the models: at the first one's floor height) */
    up.m[13] = by - w->wc[0].by;
    Mat4 room = m4_mul(&xl, &up), front = m4_mul(x, &up);
    r_draw_model(w->wc_room, &room);
    g_actor_mirror = &mw;
    actor_draw(hero);
    if (g_scare > 0) { /* Basil, right behind him - only in the mirror */
        Vec3 lb = v3(MIN(lh.x + 3.5f, X - 1.0f), lh.y, CLAMP(lh.z + (lh.z > 0 ? -2.6f : 2.6f), -Z + 1.0f, Z - 1.0f)); /* (behind him, beside: seen over his shoulder) */
        const Mat4 *x0 = xf;
        g_basil.pos = v3(x0->m[12] + x0->m[0] * lb.x + x0->m[4] * lb.y + x0->m[8] * lb.z, x0->m[13] + x0->m[1] * lb.x + x0->m[5] * lb.y + x0->m[9] * lb.z,
                         x0->m[14] + x0->m[2] * lb.x + x0->m[6] * lb.y + x0->m[10] * lb.z);
        Vec3 d = v3(-x0->m[0], 0, -x0->m[2]); /* (facing the mirror: local -x) */
        g_basil.yaw = atan2f(-d.z, d.x);
        g_basil.speed = 0, g_basil.on_ground = 1;
        actor_animate(&g_basil, dt);
        actor_draw(&g_basil);
    }
    g_actor_mirror = NULL;
    r_draw_model(w->wc_front, &front);
    actor_draw(hero);
    r_depth_near(0);
    if (g_scare > 0) { /* the light flickers: dark, light, dark ... (unevenly) */
        int k = (int)(g_scare * 11.0f);
        if ((k * 7 + 3) % 5 < 2) r_tint_screen(0x202028);
        else if (k % 3 == 0) r_tint_screen(0x707078);
    }
}

void toilet_hud(const Actor *hero, const Mat4 *vp, int sw, int sh) {
    if (T.act != WC_TOILET || !hero || !hero->leg_tint) return;
    /* the censor: a pixelated block over his lap - big squares of yellow, skin and dark, shuffled a few times a second */
    Vec3 d = v3(cosf(hero->yaw), 0, -sinf(hero->yaw));
    Vec3 c = crotch(hero, d), up = v3_add(c, v3(0, 1.0f, 0));
    const f32 *m = vp->m;
    f32 cw = m[3] * c.x + m[7] * c.y + m[11] * c.z + m[15], uw = m[3] * up.x + m[7] * up.y + m[11] * up.z + m[15];
    if (cw < 0.3f || uw < 0.3f) return;
    f32 sx = ((m[0] * c.x + m[4] * c.y + m[8] * c.z + m[12]) / cw * 0.5f + 0.5f) * (f32)sw;
    f32 sy = (0.5f - (m[1] * c.x + m[5] * c.y + m[9] * c.z + m[13]) / cw * 0.5f) * (f32)sh;
    f32 uy = (0.5f - (m[1] * up.x + m[5] * up.y + m[9] * up.z + m[13]) / uw * 0.5f) * (f32)sh;
    f32 unit = fabsf(sy - uy); /* (pixels per world unit there) */
    if (unit < 2.0f) return;
    const int N = 6;
    f32 cell = unit * 0.32f, x0 = sx - cell * N * 0.5f, y0 = sy - cell * N * 0.5f;
    static const u32 pal[6] = {0xF2CD37ff, 0xD8B42Cff, 0xE8C45Aff, 0x2a2a2aff, 0x6a4020ff, 0xB89428ff};
    u32 tick = (u32)(T.t * 7.0f);
    for (int r = 0; r < N; r++)
        for (int q = 0; q < N; q++) {
            u32 h = ((u32)(r * 7 + q * 13) + tick * 2654435761u) * 2246822519u;
            h ^= h >> 15;
            r_quad2d(x0 + q * cell, y0 + r * cell, cell + 0.5f, cell + 0.5f, 0, 0, 0, 0, 0, pal[h % 6u]);
        }
}
