/* Shadow Redbeard: the clock, the spawn, his voice, the HUD bar (see shadow.h) */
#include "shadow.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include "icons.h"
#include "atmos.h"
#include "brine.h"
#include "chief.h"
#include "army.h"
#include "giga.h"
#include "../asset/meshbuild.h"
#include "combat.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define SHADOW_PITCH 0.5f /* (Redbeard's own lines at half speed: slow and deep) */
#define SHADOW_SAY_R 110.0f

static double g_play_t, g_next = -1;
static int g_slot = -1;
static f32 g_say_t = 3.0f;
#define SHADOW_DARK_IN 60.0f
#define SHADOW_DARK_OUT 200.0f
static f32 g_dim; /* 0..1: how dark it has gone (he is out there) */

/* somewhere on the island (a pavement point), well away from him - never up on the Ice Planet or down in the space base */
static int pick_spot(const Play *p, Vec3 *out) {
    const World *w = p->w;
    const char *near = plat_getenv("BRW_SHADOW_NEAR"); /* test: right in front of him */
    if (near) {
        f32 d = (f32)atof(near);
        f32 y = p->pl->hero.yaw;
        Vec3 q = v3_add(p->me, v3_scale(v3(cosf(y), 0, -sinf(y)), d > 0 ? d : 25.0f));
        GroundHit g;
        f32 th;
        if (world_ground(w, q.x, q.z, p->me.y + 20.0f, &g)) q.y = g.y;
        else if (world_terrain(w, q.x, q.z, &th, NULL)) q.y = th;
        *out = q;
        return 1;
    }
    if (!w->nwalk) return 0;
    for (f32 lo = 250.0f; lo > 50.0f; lo -= 100.0f) /* (a small island / he is at the edge: a little closer) */
        for (int t = 0; t < 60; t++) {
            Vec3 q = w->walk[(int)play_rnd(0.0f, (f32)w->nwalk - 0.01f)];
            f32 dx = q.x - p->me.x, dz = q.z - p->me.z, d = sqrtf(dx * dx + dz * dz);
            if (q.y < -10.0f || q.y > 300.0f || d < lo || d > 480.0f) continue;
            *out = v3_add(q, v3(0, 0.3f, 0));
            return 1;
        }
    return 0;
}

static double g_every = SHADOW_EVERY;
static f32 dark_near(const Play *p, Vec3 at, f32 level) {
    f32 dx = at.x - p->me.x, dz = at.z - p->me.z;
    return level * CLAMP((SHADOW_DARK_OUT - sqrtf(dx * dx + dz * dz)) / (SHADOW_DARK_OUT - SHADOW_DARK_IN), 0.0f, 1.0f);
}
/* his wall of fire: where Redbeard stands when the sword swings the ground glows along a line across the way (WALL_WARN s: time to
 * get out), then flames shoot up out of it and burn for WALL_STAND s - whoever stands in it loses health every second */
#define WALL_N 9           /* pieces across */
#define WALL_HW 15.0f      /* half its length */
#define WALL_WARN 0.7f
#define WALL_RISE 0.35f    /* the flames shooting up */
#define WALL_STAND 8.0f
#define WALL_DEEP 1.9f     /* half its thickness */
#define WALL_DMG 3.0f      /* Redbeard, a second (21 health) */
static struct {
    int on;
    Vec3 c, dir;           /* the middle, across the wall (from the boss to Redbeard) */
    f32 t, tick, ped_t;
    f32 y[WALL_N];
    u8 ok[WALL_N];         /* (not through a house, not over an edge) */
} g_wall[2];
static Model *g_flame[2];  /* a strip of the wall: blue at the foot, yellow, orange, red tips */

static f32 wall_curve(f32 o) { return 2.6f * sinf(o * 0.16f); } /* (a little S, not a ruler) */
static Vec3 wall_spot(int k, f32 o) {
    Vec3 d = g_wall[k].dir;
    f32 b = wall_curve(o);
    return v3(g_wall[k].c.x - d.z * o + d.x * b, g_wall[k].c.y, g_wall[k].c.z + d.x * o + d.z * b);
}
static void wall_ground(const Play *p, int k) {
    for (int dir = -1; dir <= 1; dir += 2) { /* from the middle out: it stops at a house / an edge */
        int ok = 1;
        f32 y0 = g_wall[k].c.y;
        Vec3 last = v3(g_wall[k].c.x, y0 + 2.0f, g_wall[k].c.z);
        for (int j = WALL_N / 2; j >= 0 && j < WALL_N; j += dir) {
            Vec3 q = wall_spot(k, ((f32)j / (WALL_N - 1) * 2.0f - 1.0f) * WALL_HW);
            f32 th, y = y0;
            GroundHit g;
            if (world_ground(p->w, q.x, q.z, y0 + 5.0f, &g) && g.y > y0 - 6.0f) y = g.y;
            else if (world_terrain(p->w, q.x, q.z, &th, NULL)) y = th;
            Vec3 at = v3(q.x, y + 2.0f, q.z);
            if (fabsf(y - y0) > 4.0f || world_raycast(p->w, last, at) < 0.98f) ok = 0;
            g_wall[k].y[j] = y, g_wall[k].ok[j] = (u8)ok;
            y0 = y, last = at;
        }
    }
}
static int wall_in(int k, Vec3 q, f32 r) { /* q stands in the flames? */
    Vec3 d = v3_sub(q, g_wall[k].c);
    f32 o = -d.x * g_wall[k].dir.z + d.z * g_wall[k].dir.x, b = v3_dot(v3(d.x, 0, d.z), g_wall[k].dir);
    if (fabsf(o) > WALL_HW + 1.0f + r || fabsf(b - wall_curve(o)) > WALL_DEEP + r) return 0;
    int j = CLAMP((int)((o / WALL_HW + 1.0f) * 0.5f * (WALL_N - 1) + 0.5f), 0, WALL_N - 1);
    return g_wall[k].ok[j] && q.y > g_wall[k].y[j] - 2.0f && q.y < g_wall[k].y[j] + 5.0f;
}

static void wall_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    if (ps->shadow_wall) { /* a new wall from his sword */
        ps->shadow_wall = 0;
        int k = !g_wall[0].on ? 0 : !g_wall[1].on ? 1 : g_wall[0].t > g_wall[1].t ? 0 : 1; /* (both burning: the older goes) */
        Vec3 d = v3_sub(ps->wall_to, ps->wall_at);
        d.y = 0;
        f32 dl = v3_len(d);
        if (dl > 0.5f) {
            g_wall[k].on = 1, g_wall[k].t = 0, g_wall[k].tick = 0, g_wall[k].ped_t = 0;
            g_wall[k].dir = v3_scale(d, 1.0f / dl);
            g_wall[k].c = ps->wall_to;
            wall_ground(p, k);
            if (p->sfx->swish) snd_play(p->sfx->swish, 0.9f, 0.6f, play_pan_of(p, ps->wall_at), 0);
            LOG("shadow: a wall of fire at %.0f %.1f %.0f (he is %.1f away)", ps->wall_to.x, ps->wall_to.y, ps->wall_to.z, dl);
        }
    }
    Combat *c = p->cmb;
    PlayerState *pl = p->pl;
    int burnt = 0; /* (two walls crossing: only one burns him) */
    for (int k = 0; k < 2; k++) {
        if (!g_wall[k].on) continue;
        f32 t0 = g_wall[k].t;
        g_wall[k].t += dt;
        if (t0 < WALL_WARN && g_wall[k].t >= WALL_WARN && p->sfx->burn) snd_play(p->sfx->burn, 1.4f, 0.7f, play_pan_of(p, g_wall[k].c), 0);
        if (g_wall[k].t < WALL_WARN) continue;
        if (g_wall[k].t > WALL_WARN + WALL_STAND) { g_wall[k].on = 0; continue; }
        g_wall[k].tick -= dt, g_wall[k].ped_t -= dt;
        if (g_wall[k].ped_t <= 0) { /* the others in it: 1 a second */
            g_wall[k].ped_t = 1.0f;
            for (int i = 0; i < MAX_PEDS; i++) {
                const Ped *o = &ps->p[i];
                if (!o->active || o->state != PED_WALK || o->shadow || !wall_in(k, o->a.pos, 0.3f)) continue;
                peds_npc_src = 1;
                peds_hurt(ps, i, 1, g_wall[k].dir, 0);
                peds_npc_src = 0;
            }
        }
        Vec3 me = pl->in_car ? pl->car.pos : p->me;
        if (g_wall[k].tick > 0 || burnt || c->dead_t > 0 || ps->hero_safe || !wall_in(k, me, pl->in_car ? 1.5f : 0.3f)) continue;
        g_wall[k].tick = 1.0f, burnt = 1;
        if (pl->in_car) c->car_hp -= 0.6f, c->car_hurt_t = 0.4f;
        else combat_damage(c, WALL_DMG);
        combat_kick(c, 0.3f, 0.5f, 0.2f);
        LOG("shadow: Redbeard burns in the wall of fire (hp %.1f)", c->hp);
    }
}

/* his stun: SHOCK_N waves run out from him over the ground, one after the other. One that reaches Redbeard freezes him for ICE_TIME s -
 * unless he jumps over it, or a house is between them. A frozen one is not frozen again by the same waves */
#define SHOCK_N 3
#define SHOCK_GAP 0.45f /* seconds between two waves */
#define SHOCK_V 26.0f
#define SHOCK_R 30.0f
#define SHOCK_H 1.5f    /* feet higher than this over the ground there: over it */
#define ICE_TIME 2.0f
static struct { int on, hit; Vec3 c; f32 t; } g_shock;
static f32 g_charge_t; /* gathering power this long */
static Model *g_wave;  /* a ring of light, radius 1 (additive) */

static void shock_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    PlayerState *pl = p->pl;
    int si = peds_shadow(ps);
    if (si >= 0 && ps->p[si].charge) {
        if (ps->p[si].state != PED_WALK) ps->p[si].charge = 0; /* (knocked over: broken) */
        if (g_charge_t <= 0 && p->sfx->magic) snd_play(p->sfx->magic, 1.3f, 0.45f, play_pan_of(p, ps->p[si].a.pos), 0);
        g_charge_t += dt;
    } else g_charge_t = 0;
    if (ps->shadow_shock) {
        ps->shadow_shock = 0;
        g_shock.on = 1, g_shock.hit = 0, g_shock.t = 0, g_shock.c = ps->shock_at;
        LOG("shadow: shock waves from %.0f %.1f %.0f (Redbeard %.1f away)", g_shock.c.x, g_shock.c.y, g_shock.c.z, v3_dist_xz(g_shock.c, p->me));
    }
    if (!g_shock.on) return;
    f32 t0 = g_shock.t;
    g_shock.t += dt;
    Vec3 me = pl->in_car ? pl->car.pos : p->me;
    f32 d = v3_dist_xz(me, g_shock.c), over = me.y - play_ground_y(p->w, me);
    for (int k = 0; k < SHOCK_N; k++) {
        f32 at = k * SHOCK_GAP, r0 = (t0 - at) * SHOCK_V, r1 = (g_shock.t - at) * SHOCK_V;
        if (t0 <= at && g_shock.t > at) { /* off it goes */
            if (p->sfx->boom) snd_play(p->sfx->boom, 1.0f, 0.55f + 0.1f * k, play_pan_of(p, g_shock.c), 0);
            if (d < 60.0f) combat_kick(p->cmb, 0.35f, 0.4f, 0.2f);
        }
        if (g_shock.hit || r1 < 0 || r1 > SHOCK_R || d < r0 - 0.6f || d > r1 + 0.6f) continue;
        Combat *c = p->cmb;
        if (over > SHOCK_H || fabsf(me.y - g_shock.c.y) > 9.0f || c->dead_t > 0 || c->safe_t > 0 || ps->hero_safe || pl->swimming || giga_active()) continue;
        Vec3 h = v3(0, 2.5f, 0);
        if (world_raycast(p->w, v3_add(g_shock.c, h), v3_add(me, h)) < 0.98f) continue;
        g_shock.hit = 1;
        pl->ice_t = ICE_TIME;
        if (!pl->in_car) pl->hero.vel = v3(0, 0, 0);
        if (p->sfx->magic) snd_play(p->sfx->magic, 1.2f, 1.7f, 0, 0);
        combat_kick(c, 0.4f, 0.8f, 0.3f);
        LOG("shadow: a shock wave froze Redbeard (wave %d, %.1f away, frame %d)", k + 1, d, p->frame);
    }
    if (g_shock.t > (SHOCK_N - 1) * SHOCK_GAP + SHOCK_R / SHOCK_V) g_shock.on = 0;
}

static void wave_draw(const Play *p, Vec3 c, f32 r, f32 h) { /* lying on the slope of the ground there */
    f32 e = MAX(2.0f, r * 0.5f), y = play_ground_y(p->w, c);
    f32 gx = (play_ground_y(p->w, v3(c.x + e, y + 2.0f, c.z)) - play_ground_y(p->w, v3(c.x - e, y + 2.0f, c.z))) / (2.0f * e);
    f32 gz = (play_ground_y(p->w, v3(c.x, y + 2.0f, c.z + e)) - play_ground_y(p->w, v3(c.x, y + 2.0f, c.z - e))) / (2.0f * e);
    gx = CLAMP(gx, -0.5f, 0.5f), gz = CLAMP(gz, -0.5f, 0.5f);
    Mat4 m = {{r, r * gx, 0, 0, 0, h, 0, 0, 0, r * gz, r, 0, c.x, y + 0.25f, c.z, 1}};
    r_draw_model(g_wave, &m);
}
static void shock_draw(const Play *p) {
    int si = peds_shadow(p->peds);
    int ch = si >= 0 && p->peds->p[si].charge && g_charge_t > 0;
    if (!g_wave || (!ch && !g_shock.on)) return;
    r_fog(0);
    r_depth_write(0);
    r_blend_add(1);
    if (ch) /* gathering: rings run in to him, faster and faster */
        for (int k = 0; k < 2; k++) {
            f32 u = fmodf(g_charge_t * (1.0f + g_charge_t) + k * 0.5f, 1.0f);
            wave_draw(p, p->peds->p[si].a.pos, 1.5f + 9.0f * (1.0f - u), 1.0f + 5.0f * u);
        }
    if (g_shock.on)
        for (int k = 0; k < SHOCK_N; k++) {
            f32 r = (g_shock.t - k * SHOCK_GAP) * SHOCK_V;
            if (r > 0.5f && r < SHOCK_R) wave_draw(p, g_shock.c, r, 3.2f * (1.0f - 0.7f * r / SHOCK_R));
        }
    r_blend_add(0);
    r_depth_write(1);
    r_fog(1);
    if (ch) {
        f32 k = MIN(1.0f, g_charge_t / 1.5f);
        for (int s = 0; s < 2; s++) atmos_wglow(actor_hand_s(&p->peds->p[si].a, s), 1.0f + 2.5f * k, 0.5f + 0.5f * k, 200.0f);
    }
}
static void wave_model(Arena *a) {
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 2.0f)) return;
    f32 uv[8] = {0};
    for (int k = 0; k < 28; k++) {
        f32 a0 = 6.2831853f * k / 28, a1 = 6.2831853f * (k + 1) / 28;
        Vec3 u = v3(cosf(a0), 0, sinf(a0)), v = v3(cosf(a1), 0, sinf(a1)), up = v3(0, 1, 0);
        for (int q = 0; q < 2; q++) { /* a wall of light fading upwards; a band on the ground fading inwards */
            Vec3 f[4] = {u, q ? v3_scale(u, 0.8f) : v3_add(u, up), q ? v3_scale(v, 0.8f) : v3_add(v, up), v}, g[4] = {f[3], f[2], f[1], f[0]};
            u32 c[4] = {q ? 0x3890d8 : 0x70c8ff, 0, 0, q ? 0x3890d8 : 0x70c8ff};
            mb_quad4(&mb, f, uv, c), mb_quad4(&mb, g, uv, c);
        }
    }
    g_wave = mb_finish(&mb, "shock wave");
}

static void flame_models(Arena *a) {
    static const f32 w = WALL_HW * 2.0f / (WALL_N - 1) * 1.15f;
    for (int m = 0; m < 2; m++) {
        MeshBuilder mb;
        if (!mb_begin(&mb, a, 8.0f)) return;
        u32 r = 77u + 991u * (u32)m;
        for (int q = 0; q < 14; q++) { /* tongues: each a kite in three colours, at all depths and turned a little */
            r = r * 1664525u + 1013904223u;
            f32 x = ((f32)q / 13.0f - 0.5f) * w, z = ((f32)((r >> 8) & 255) / 255.0f - 0.5f) * 2.4f, h = 2.6f + 3.4f * (f32)((r >> 16) & 255) / 255.0f;
            f32 hw = 0.42f + 0.25f * (f32)((r >> 24) & 255) / 255.0f, lean = ((f32)((r >> 12) & 255) / 255.0f - 0.5f) * 1.2f, tz = ((r >> 5) & 1) ? 0.25f : -0.25f, uv[6] = {0};
            int blue = (r >> 27) % 3u == 0;
            u32 foot = blue ? 0x4A50FF : 0xFF7A10, mid = blue ? 0xB070FF : 0xFFE050, tip = (r >> 20) & 1 ? 0xE03008 : 0xFF8A18;
            Vec3 f0 = v3(x - hw * 0.7f, -0.3f, z - tz), f1 = v3(x + hw * 0.7f, -0.3f, z + tz), m0 = v3(x - hw + lean * 0.3f, h * 0.38f, z - tz), m1 = v3(x + hw + lean * 0.3f, h * 0.38f, z + tz), tp = v3(x + lean, h, z);
            Vec3 t1[3] = {f0, f1, m1}, t2[3] = {f0, m1, m0}, t3[3] = {m0, m1, tp};
            u32 c1[3] = {foot, foot, mid}, c2[3] = {foot, mid, mid}, c3[3] = {mid, mid, tip};
            for (int s = 0; s < 2; s++) { /* (both sides) */
                mb_tri(&mb, t1, uv, c1), mb_tri(&mb, t2, uv, c2), mb_tri(&mb, t3, uv, c3);
                Vec3 v; u32 c;
                v = t1[1], t1[1] = t1[2], t1[2] = v, c = c1[1], c1[1] = c1[2], c1[2] = c;
                v = t2[1], t2[1] = t2[2], t2[2] = v, c = c2[1], c2[1] = c2[2], c2[2] = c;
                v = t3[0], t3[0] = t3[1], t3[1] = v, c = c3[0], c3[0] = c3[1], c3[1] = c;
            }
        }
        g_flame[m] = mb_finish(&mb, "wall of fire");
    }
}

void shadow_wall_draw(const Play *p) {
    shock_draw(p);
    f32 t = (f32)p->now;
    for (int k = 0; k < 2; k++) {
        if (!g_wall[k].on || !g_flame[1] || v3_dist_xz(g_wall[k].c, p->eye) > 260.0f) continue;
        f32 age = g_wall[k].t - WALL_WARN, up = age < 0 ? 0 : MIN(1.0f, age / WALL_RISE) * CLAMP((WALL_STAND - age) / 0.8f, 0.0f, 1.0f);
        Vec3 d = g_wall[k].dir;
        for (int j = 0; j < WALL_N; j++) {
            if (!g_wall[k].ok[j]) continue;
            Vec3 q = wall_spot(k, ((f32)j / (WALL_N - 1) * 2.0f - 1.0f) * WALL_HW);
            q.y = g_wall[k].y[j];
            if ((j & 1) == 0) atmos_oglow(v3_add(q, v3(0, 0.4f + 1.6f * up, 0)), age < 0 ? 2.5f + 1.5f * g_wall[k].t / WALL_WARN : 6.0f * up + 1.0f, age < 0 ? 0.7f : 0.55f, 220.0f);
            if (up <= 0.02f) continue;
            for (int r = 0; r < 2; r++) { /* two rows licking out of step, mirrored now and then (~10 a second: stop motion) */
                f32 st = floorf(t * 10.0f + (f32)j * 0.37f), h = up * (1.2f + 0.4f * sinf(st * 2.3f + (f32)(j * 3 + r * 5))), mi = sinf(st * 4.1f + (f32)(j + r * 7)) > 0 ? 1.0f : -1.0f;
                f32 b = r ? 0.7f : -0.7f;
                Mat4 m = {{-d.z * mi, 0, d.x * mi, 0, 0, h, 0, 0, d.x * mi, 0, d.z * mi, 0, q.x + d.x * b, q.y, q.z + d.z * b, 1}};
                r_draw_model(g_flame[(j + r) & 1], &m);
            }
        }
    }
}

void shadow_update(Play *p, f32 dt) {
    wall_update(p, dt);
    shock_update(p, dt);
    if (g_next < 0) {
        const char *t = plat_getenv("BRW_SHADOW"); /* test: the first one after this many seconds */
        g_next = t ? atof(t) : SHADOW_FIRST;
        g_every = plat_getenv("BRW_SHADOW_EVERY") ? atof(plat_getenv("BRW_SHADOW_EVERY")) : SHADOW_EVERY; /* (test) */
    }
    g_play_t += dt;
    int si = peds_shadow(p->peds);
    if (si < 0 && g_slot >= 0) { /* he is down */
        const Ped *pd = &p->peds->p[g_slot];
        if (pd->active && pd->shadow == 1 && pd->hp <= 0) {
            Combat *c = p->cmb;
            snprintf(c->msg, sizeof c->msg, "[SKULL][STAR] YOU DEFEATED SHADOW REDBEARD!");
            c->msg_t = 5.0f;
            p->sfx->hurra_t = 3.0f;
            LOG("shadow: beaten at %.0f %.0f after %.0f s of play", pd->a.pos.x, pd->a.pos.z, g_play_t);
        }
        g_slot = -1;
    }
    if (si >= 0) g_slot = si;
    if (g_play_t >= g_next) {
        Vec3 at;
        if (si >= 0) { /* the last one is still out there: no second one */
            Ped *op = &p->peds->p[si];
            /* 17-12 ("the army came twice and he never did"): he never goes away by himself - stuck far off (in a house,
             * under the ground) he counted as out there for ever. Far from Redbeard when the next is due: he comes again from nearby */
            if (v3_len(v3_sub(op->a.pos, p->me)) > 200.0f && pick_spot(p, &at)) {
                LOG("shadow: the old one at %.0f %.1f %.0f is far off - comes again at %.0f %.1f %.0f", op->a.pos.x, op->a.pos.y, op->a.pos.z, at.x, at.y, at.z);
                op->a.pos = at;
                op->a.vel = v3(0, 0, 0);
                g_say_t = 2.0f;
            }
            g_next += g_every;
        }
        else if (pick_spot(p, &at) && (si = peds_spawn_shadow(p->peds, at)) >= 0) {
            g_slot = si;
            g_next += g_every;
            g_say_t = 2.0f;
            LOG("shadow: Shadow Redbeard at %.0f %.1f %.0f (%.0f away) after %.0f s of play", at.x, at.y, at.z, v3_len(v3_sub(at, p->me)), g_play_t);
        } else g_next = g_play_t + 1.0; /* (try again in a second) */
    }
    /* 19-12 (it went dark all over the island and he could not be found): dark only near an event boss - full within
     * SHADOW_DARK_IN, none beyond SHADOW_DARK_OUT - and the harder the boss, the darker: the chief a little, Basil-Brine more, the
     * knights' army more again, Shadow Redbeard the darkest (the Ice Planet's mutant: none) */
    f32 dim_want = 0.0f;
    Vec3 bp;
    if (si >= 0 && p->peds->p[si].hp > 0) dim_want = MAX(dim_want, dark_near(p, p->peds->p[si].a.pos, 1.0f));
    if (army_song(&bp)) dim_want = MAX(dim_want, dark_near(p, bp, 0.7f));
    if (brine_where(&bp)) dim_want = MAX(dim_want, dark_near(p, bp, 0.5f));
    if (chief_where(&bp)) dim_want = MAX(dim_want, dark_near(p, bp, 0.25f));
    g_dim += CLAMP(dim_want - g_dim, -dt / 4.0f, dt / 4.0f); /* (4 s in / out) */
    if (TESTENV("BRW_DIM_NOW")) g_dim = dim_want; /* test (the boss sheet): no fade */
    if (si < 0) return;
    const Ped *pd = &p->peds->p[si];
    Vec3 d = v3_sub(pd->a.pos, p->me);
    f32 dl = v3_len(d);
    static int lg;
    if (TESTENV("BRW_LOGSHADOW") && ++lg % 60 == 0) LOG("shadow %d: at %.1f %.1f %.1f, %.1f away, hp %d state %d", si, pd->a.pos.x, pd->a.pos.y, pd->a.pos.z, dl, pd->hp, pd->state);
    if ((g_say_t -= dt) <= 0) { /* he talks like Redbeard - slow and deep */
        g_say_t = play_rnd(6.0f, 12.0f);
        Sfx *x = p->sfx;
        int n = x->ncr_n + x->ncr_p;
        if (n && dl < SHADOW_SAY_R && pd->state == PED_WALK) {
            int k = (int)play_rnd(0.0f, (f32)n - 0.01f);
            Sound *s = k < x->ncr_n ? x->cr_n[k] : x->cr_p[k - x->ncr_n];
            Vec3 cr = v3(-p->cam_fwd.z, 0, p->cam_fwd.x);
            f32 pan = dl > 1.0f ? CLAMP(v3_dot(d, cr) / dl, -1.0f, 1.0f) * 0.7f : 0.0f;
            snd_play(s, 2.6f * powf(1.0f - dl / SHADOW_SAY_R, 1.2f), SHADOW_PITCH, pan, 0);
        }
    }
}

#define BEAM_LV 6
static Model *g_beam[4][BEAM_LV]; /* the beam, brighter and brighter (additive: the colour is how strong it is) - [1]: 17-12, Basil-Brine's purple one */
void shadow_init(Arena *a) {
    memset(g_wall, 0, sizeof g_wall);
    memset(&g_shock, 0, sizeof g_shock), g_charge_t = 0;
    if (g_beam[0][0]) return;
    flame_models(a);
    wave_model(a);
    static const u8 k_col[4][2][3] = {{{110, 8, 10}, {230, 40, 30}}, {{80, 10, 120}, {180, 70, 240}}, {{120, 100, 10}, {255, 230, 60}}, {{10, 50, 140}, {60, 150, 255}}}; /* (outer, inner; 2: the chief's yellow, 3: the army's blue) */
    for (int c = 0; c < 4; c++)
        for (int l = 0; l < BEAM_LV; l++) {
            MeshBuilder mb;
            if (!mb_begin(&mb, a, 300.0f)) return;
            f32 k = (f32)(l + 1) / BEAM_LV;
            u32 col[2];
            for (int q = 0; q < 2; q++)
                col[q] = ((u32)(k_col[c][q][0] * k) << 16) | ((u32)(k_col[c][q][1] * k) << 8) | (u32)(k_col[c][q][2] * k);
            mb_box(&mb, v3(-1.0f, 0, -1.0f), v3(1.0f, 260.0f, 1.0f), col[0]);
            mb_box(&mb, v3(-0.4f, 0, -0.4f), v3(0.4f, 260.0f, 0.4f), col[1]);
            g_beam[c][l] = mb_finish(&mb, c == 3 ? "army beam" : c == 2 ? "chief beam" : c ? "brine beam" : "shadow beam");
        }
}
void shadow_beam(const Play *p) {
    int si = peds_shadow(p->peds);
    if (si < 0) return;
    const Ped *pd = &p->peds->p[si];
    if (!pd->active || pd->hp <= 0) return;
    shadow_beam_at(p, pd->a.pos, 0);
}
void shadow_beam_at(const Play *p, Vec3 at, int purple) {
    Model *const *beam = g_beam[purple >= 2 && purple <= 3 ? purple : purple ? 1 : 0];
    if (!beam[BEAM_LV - 1]) return;
    Vec3 d = v3_sub(at, p->eye);
    f32 dl = sqrtf(d.x * d.x + d.z * d.z), k = CLAMP((dl - BOSS_BEAM0) / (BOSS_BEAM1 - BOSS_BEAM0), 0.0f, 1.0f);
    int l = (int)(k * BEAM_LV + 0.5f) - 1;
    if (l < 0) return;
    f32 pulse = 0.9f + 0.1f * sinf((f32)p->now * 2.3f), wd = (1.4f + dl * 0.012f) * pulse; /* (wider far away: still a few pixels) */
    Mat4 m = {{wd, 0, 0, 0, 0, 1, 0, 0, 0, 0, wd, 0, at.x, at.y - 2.0f, at.z, 1}};
    r_fog(0);
    r_depth_write(0);
    r_blend_add(1);
    r_draw_model(beam[MIN(l, BEAM_LV - 1)], &m);
    r_blend_add(0);
    r_depth_write(1);
    r_fog(1);
}

void shadow_voice(Play *p, int ped, Vec3 at, int dying) {
    Sfx *x = p->sfx;
    Vec3 d = v3_sub(at, p->me);
    f32 dl = v3_len(d);
    if (!x->ncr_n || dl > SHADOW_SAY_R) return;
    Vec3 cr = v3(-p->cam_fwd.z, 0, p->cam_fwd.x);
    f32 pan = dl > 1.0f ? CLAMP(v3_dot(d, cr) / dl, -1.0f, 1.0f) * 0.7f : 0.0f;
    snd_play(x->cr_n[(int)play_rnd(0.0f, (f32)x->ncr_n - 0.01f)], 2.8f * powf(1.0f - dl / SHADOW_SAY_R, 1.2f), dying ? 0.4f : SHADOW_PITCH, pan, 0);
    (void)ped;
}

void shadow_hud(const Play *p, int sw, int sh, f32 sc) {
    int si = peds_shadow(p->peds);
    if (si < 0) return;
    const Ped *pd = &p->peds->p[si];
    Vec3 d = v3_sub(pd->a.pos, p->me);
    if (d.x * d.x + d.z * d.z > 90.0f * 90.0f || fabsf(d.y) > 30.0f) return;
    f32 bw = MIN(sw * 0.4f, 200.0f * sc), bh = 6.0f * sc, x = (sw - bw) * 0.5f, y = 26.0f * sc;
    f32 k = CLAMP((f32)pd->hp / (f32)SHADOW_HP, 0.0f, 1.0f);
    icon_text_draw("[SKULL]", x - 14.0f * sc, y - 2.0f * sc, sc, 0xffffffff);
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, 0xd81010ff);
    (void)sh;
}

u32 shadow_tint(u32 tint) {
    if (g_dim <= 0.001f) return tint;
    static const f32 k_dark[3] = {0.58f, 0.46f, 0.52f}; /* darker, a little purple-red */
    f32 k = g_dim * g_dim * (3.0f - 2.0f * g_dim);
    u32 out = 0;
    for (int c = 0; c < 3; c++) {
        f32 v = (f32)((tint >> (16 - 8 * c)) & 255) * (1.0f - k * (1.0f - k_dark[c]));
        out |= (u32)CLAMP((int)v, 0, 255) << (16 - 8 * c);
    }
    return out;
}

void shadow_glow(const Play *p) {
    int si = peds_shadow(p->peds);
    if (si < 0) return;
    const Ped *pd = &p->peds->p[si];
    if (!pd->active || pd->hp <= 0) return;
    Vec3 at = pd->a.pos;
    f32 pulse = 0.85f + 0.15f * sinf((f32)p->now * 3.1f);
    atmos_rpool(at, 12.0f * pulse);
    atmos_rglow(v3_add(at, v3(0, 2.2f, 0)), 6.5f * pulse, 0.75f, 260.0f);
}
