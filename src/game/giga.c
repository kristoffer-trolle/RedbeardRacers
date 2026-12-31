/* GIGA REDBEARD - see giga.h */
#include "giga.h"
#include "combat.h"
#include "kaiju.h"
#include "police.h"
#include "../platform/platform.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static f32 g_left;     /* seconds left (0 = not giga); counts down from GIGA_TIME + 2 * GIGA_GROW */
static f32 g_big;      /* how big he gets this time (taller than the island's highest point) */
static f32 g_scale = 1.0f;
static f32 g_sweep;    /* the next sweep of everything under his feet */
static f32 g_laugh_t;  /* the next laugh */
static int g_laugh_ch = -1, g_step, g_foot;
static u32 g_rng = 0x6a17b3u;

static f32 grnd(f32 lo, f32 hi) {
    g_rng = g_rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * (f32)(g_rng >> 8) / 16777216.0f;
}

static f32 turnf(f32 a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

#define FIG_H 4.6f /* a minifig's height at scale 1 */

void giga_init(void) {
    g_left = 0, g_scale = 1.0f, g_laugh_ch = -1;
}

int giga_near(const World *w, Vec3 p) {
    if (w->witch_pot.y == 0) return 0;
    Vec3 d = v3_sub(w->witch_pot, p);
    return d.x * d.x + d.z * d.z < 4.5f * 4.5f && fabsf(d.y) < 6.0f;
}

int giga_active(void) { return g_left > 0; }
f32 giga_far(f32 r) { return g_left > 0 ? MAX(r, 260.0f) : r; }
f32 giga_scale(void) { return g_scale; }
f32 giga_cam(void) { return g_big > 1.0f ? CLAMP((g_scale - 1.0f) / (g_big - 1.0f), 0.0f, 1.0f) : 0.0f; }

static f32 smooth(f32 t) {
    t = CLAMP(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

int giga_buy(Play *p) {
    Combat *c = p->cmb;
    if (g_left > 0) return 0;
    if (c->gold < GIGA_PRICE) {
        snprintf(c->msg, sizeof c->msg, "[GOLD][X] NOT ENOUGH GOLD");
        c->msg_t = 2.5f;
        return 0;
    }
    c->gold -= GIGA_PRICE;
    f32 top = 135.0f; /* (the trees on the island reach ~131) */
    const HeightField *f = &p->w->hf[0];
    for (int i = 0; f->h && i < f->nx * f->nz; i++) top = fmaxf(top, f->h[i]);
    g_big = (top + 30.0f) / FIG_H; /* his head over the highest point even down at the sea */
    g_left = GIGA_TIME + 2.0f * GIGA_GROW;
    if (TESTENV("BRW_GIGA_TIME")) g_left = (f32)atof(TESTENV("BRW_GIGA_TIME")) + 2.0f * GIGA_GROW; /* (test: shorter) */
    g_sweep = 0, g_laugh_t = 1.0f, g_step = (int)floorf(p->pl->hero.walk_phase / 3.14159265f);
    snprintf(c->msg, sizeof c->msg, "[WITCH][STAR] GIGA REDBEARD!");
    c->msg_t = 3.0f;
    combat_magic_size(c, v3_add(p->pl->hero.pos, v3(0, 2.0f, 0)), 2.4f);
    if (TESTENV("BRW_LOGGIGA")) LOG("giga: drunk, gold %d, highest point %.1f -> scale %.1f", c->gold, top, g_big);
    return 1;
}

void giga_move(Play *p, f32 mx, f32 mz, int run, f32 dt) {
    Actor *h = &p->pl->hero;
    const World *w = p->w;
    f32 ml = sqrtf(mx * mx + mz * mz);
    if (ml > 1.0f) mx /= ml, mz /= ml, ml = 1.0f;
    f32 grown = giga_cam(), sp = (run ? 120.0f : 70.0f) * grown; /* (no faster than he is big) */
    { /* 17-12 (he waded out past the sea's edge until he stood in nothing): only where there is a sea floor,
       * with a margin ahead - at the world's edge he stops */
        f32 nx = h->pos.x + mx * sp * dt, nz = h->pos.z + mz * sp * dt, t0, t1;
        if (world_terrain(w, nx, nz, &t0, NULL) && world_terrain(w, nx + mx * 40.0f, nz + mz * 40.0f, &t1, NULL)) h->pos.x = nx, h->pos.z = nz;
        else if (world_terrain(w, nx, h->pos.z, &t0, NULL) && world_terrain(w, nx + mx * 40.0f, h->pos.z, &t1, NULL)) h->pos.x = nx; /* (slides along the edge) */
        else if (world_terrain(w, h->pos.x, nz, &t0, NULL) && world_terrain(w, h->pos.x, nz + mz * 40.0f, &t1, NULL)) h->pos.z = nz;
    }
    if (ml > 0.1f) h->yaw += turnf(atan2f(-mz, mx) - h->yaw) * CLAMP(5.0f * dt, 0, 1);
    f32 th;
    f32 gy = world_terrain(w, h->pos.x, h->pos.z, &th, NULL) ? fmaxf(th, -12.0f) : -12.0f; /* (in the sea he wades) */
    if (grown < 0.3f) { /* still small enough: stays on the floor he stands on (the witch's platform) */
        GroundHit g;
        if (world_ground(w, h->pos.x, h->pos.z, h->pos.y + 2.0f, &g)) gy = g.y;
    }
    h->pos.y += (gy - h->pos.y) * CLAMP(4.0f * dt, 0, 1);
    h->vel = v3(0, 0, 0);
    h->on_ground = 1;
    h->on_ladder = 0;
    h->swim = 0;
    h->speed = ml > 0.1f ? 6.0f : 0.0f; /* (slow, huge strides: the walk cycle at a stroll) */
    actor_animate(h, dt);
}

/* everything within r of c (on the ground round his feet) dies or blows up - not his friends, not his own vehicles */
static int squash(Play *p, Vec3 c, f32 r) {
    int n = 0;
    Peds *ps = p->peds;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD || peds_loyal(ps, i)) continue;
        Vec3 d = v3_sub(pd->a.pos, c);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (dl < r && d.y < r && d.y > -r * 0.5f) peds_hurt(ps, i, 99, v3(d.x / dl, 0.6f, d.z / dl), 60.0f), n++;
    }
    Traffic *tr = p->traffic;
    for (int k = 0; k < tr->n; k++) {
        Vec3 d = v3_sub(tr->cars[k].pos, c);
        if (tr->cars[k].active && tr->cars[k].hp > 0 && d.x * d.x + d.z * d.z < r * r && fabsf(d.y) < r) traffic_wreck(&tr->cars[k]), n++;
    }
    police_blast(c, r);
    World *w = p->w;
    for (int b = 0; b < w->nbrk; b++) {
        Vec3 d = v3_sub(w->brk[b].p, c);
        if (d.x * d.x + d.z * d.z < r * r && fabsf(d.y) < r && smash_prop(w, b, v3_norm(v3(d.x, 0.5f, d.z)), 40.0f)) n++;
    }
    return n;
}

/* his blow (the fist, the sword, the chainsaw): it lands on the ground in front of him and takes all that is there, or on the
 * Brickosaurus when that is within reach - he turns to it */
#define GIGA_REACH 3.4f /* x his size */
static void blow(Play *p, f32 big) {
    static int was;
    Combat *c = p->cmb;
    Actor *h = &p->pl->hero;
    int on = c->punch_t > 0 && big > 0.3f;
    Vec3 at;
    int it = on && kaiju_near(h->pos, GIGA_REACH * g_scale, &at);
    if (it) h->yaw = atan2f(-(at.z - h->pos.z), at.x - h->pos.x);
    on = on && c->punched;
    if (on && !was) {
        if (it) at.y += 45.0f;
        else at = v3_add(h->pos, v3_scale(v3(cosf(h->yaw), 0, -sinf(h->yaw)), 1.9f * g_scale));
        combat_explode_big(c, v3_add(at, v3(0, 1.0f, 0)), 1.5f + big);
        if (p->sfx->boom) snd_play(p->sfx->boom, 1.2f, grnd(0.45f, 0.55f), 0, 0);
        combat_kick(c, 0.9f * big, 0.9f * big, 0.3f);
        if (it) kaiju_punch(p, c->weapon == WPN_FIST ? 60 : 90);
        else squash(p, at, g_scale * 1.2f);
        if (TESTENV("BRW_LOGGIGA")) LOG("giga: a blow %s", it ? "on the Brickosaurus" : "on the ground");
    }
    was = on;
}

/* 19-12: the witch can't be hurt while he is giga and for a while after (his footsteps' blasts trampled her to death
 * right after the soup) - she is the one post of the pirates' group with pad 64 */
#define WITCH_SAFE 20.0f
static void witch_guard(Play *p, f32 dt) {
    static f32 safe;
    static int was;
    if (g_left > 0) safe = WITCH_SAFE; else if (safe > 0) safe -= dt;
    int on = safe > 0;
    if (!on && !was) return;
    const World *w = p->w;
    Peds *ps = p->peds;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || !pd->post || pd->post > w->nposts) continue;
        const __typeof__(w->posts[0]) *po = &w->posts[pd->post - 1];
        if (po->group == GROUP_PIRATES && (po->pad & 64)) {
            pd->nohurt = (u8)on;
            if (TESTENV("BRW_LOGGIGA") && p->frame % 60 == 0) LOG("giga: witch ped %d state %d hp %d safe %.1f", i, pd->state, pd->hp, safe);
        }
    }
    if (was != on && TESTENV("BRW_LOGGIGA")) LOG("giga: the witch %s", on ? "can't be hurt" : "can be hurt again");
    was = on;
}

void giga_update(Play *p, f32 dt) {
    Actor *h = &p->pl->hero;
    Combat *c = p->cmb;
    witch_guard(p, dt);
    if (g_left <= 0) return;
    if (p->pl->in_car) p->pl->in_car = 0; /* (never: X does nothing while giga) */
    g_left -= dt;
    f32 gone = GIGA_TIME + 2.0f * GIGA_GROW - g_left;
    f32 k = gone < GIGA_GROW ? smooth(gone / GIGA_GROW) : g_left < GIGA_GROW ? smooth(g_left / GIGA_GROW) : 1.0f;
    g_scale = 1.0f + (g_big - 1.0f) * k;
    if (g_left <= 0) { /* small again: on the floor where he is */
        g_left = 0, g_scale = 1.0f;
        GroundHit g;
        if (world_ground(p->w, h->pos.x, h->pos.z, h->pos.y + 6.0f, &g)) h->pos.y = g.y;
        h->draw_scale = 0;
        if (g_laugh_ch >= 0) snd_stop(g_laugh_ch);
        g_laugh_ch = -1;
        if (TESTENV("BRW_LOGGIGA")) LOG("giga: over at %.0f %.1f %.0f", h->pos.x, h->pos.y, h->pos.z);
        return;
    }
    h->draw_scale = g_scale;
    c->hp = combat_max_hp(c); /* nothing hurts him */
    c->dead_t = 0;
    f32 big = giga_cam();
    /* his feet sweep everything under them (a few times a second) */
    if ((g_sweep -= dt) <= 0 && big > 0.3f) {
        g_sweep = 0.15f;
        int n = squash(p, h->pos, g_scale * 1.1f);
        if (n && TESTENV("BRW_LOGGIGA")) LOG("giga: squashed %d", n);
    }
    blow(p, big);
    /* every footstep: BOOM */
    int st = (int)floorf(h->walk_phase / 3.14159265f);
    if (st != g_step && big > 0.3f) {
        g_foot ^= 1;
        Vec3 f = v3(cosf(h->yaw), 0, -sinf(h->yaw)), side = v3(-f.z, 0, f.x);
        Vec3 at = v3_add(h->pos, v3_add(v3_scale(side, (g_foot ? 0.45f : -0.45f) * g_scale), v3_scale(f, 0.3f * g_scale)));
        combat_explode_big(c, v3_add(at, v3(0, 1.0f, 0)), 0.6f + 0.7f * big); /* (small: the smoke hid him) */
        if (p->sfx->boom) snd_play(p->sfx->boom, 1.0f, grnd(0.33f, 0.42f), 0, 0);
        combat_kick(c, 0.7f * big, 0.6f * big, 0.25f);
        squash(p, at, g_scale * 0.9f);
    }
    g_step = st;
    /* he laughs all the time (a deep giant's laugh) - not while he shrinks */
    if (g_left > GIGA_GROW && (g_laugh_ch < 0 || !snd_playing(g_laugh_ch)) && (g_laugh_t -= dt) <= 0) {
        Sound *l = p->sfx->laugh[(g_rng >> 9) & 1];
        if (!l) l = p->sfx->laugh[0];
        if (l) g_laugh_ch = snd_play(l, 1.4f, grnd(0.62f, 0.72f), 0, 0);
        g_laugh_t = grnd(0.3f, 1.2f);
    }
}
