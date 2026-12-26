/* The tornado round Redbeard (tornado.h); while a power-up that comes and goes rests, a little sign of it by his feet: a small
 * whirl (the tornado), a clock face on the ground (slow time) */
#include <math.h>
#include <string.h>

#include "tornado.h"
#include "giga.h"
#include "police.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"

#define RINGS 7
#define SEGS 14
#define BITS 9

static struct {
    Model *ring, *bits, *dial, *hand;
    f32 rest, clock; /* 0..1: the little whirl / the clock by his feet */
    Sound *wind;
    int ch;
    f32 k;    /* 0..1: how much of it there is (it grows and dies down) */
    f32 turn; /* its angle */
    f32 prop_t;
    int nped, ncar, nprop;
} T;

void tornado_init(Arena *a, const char *root) {
    memset(&T, 0, sizeof T);
    T.ch = -1;
    T.wind = snd_load(a, root, "sfx/tornado.bra");
    MeshBuilder mb;
    if (mb_begin(&mb, a, 2.0f)) { /* a band of air, radius 1, height 1, wider at the top; streaks: dense and thin by turns */
        static const u8 al[SEGS] = {0x98, 0x70, 0x48, 0x20, 0x08, 0x30, 0x80, 0xa0, 0x60, 0x28, 0x08, 0x18, 0x50, 0x88};
        mb.alpha_rgb = 1;
        f32 uv[8] = {0};
        for (int k = 0; k < SEGS; k++) {
            f32 a0 = 6.2831853f * k / SEGS, a1 = 6.2831853f * (k + 1) / SEGS, y0 = 0.25f * k / SEGS, y1 = 0.25f * (k + 1) / SEGS;
            u32 c0 = (u32)al[k] << 24 | 0xe4ecf4, c1 = (u32)al[(k + 1) % SEGS] << 24 | 0xc8d4e0;
            Vec3 q[4] = {v3(cosf(a0) * 0.88f, y0, sinf(a0) * 0.88f), v3(cosf(a0) * 1.08f, y0 + 0.8f, sinf(a0) * 1.08f),
                         v3(cosf(a1) * 1.08f, y1 + 0.8f, sinf(a1) * 1.08f), v3(cosf(a1) * 0.88f, y1, sinf(a1) * 0.88f)};
            u32 c[4] = {c0 & 0x7fffffff, c0, c1, c1 & 0x7fffffff};
            mb_quad4(&mb, q, uv, c);
            Vec3 r[4] = {q[3], q[2], q[1], q[0]};
            u32 d[4] = {c[3], c[2], c[1], c[0]};
            mb_quad4(&mb, r, uv, d);
        }
        T.ring = mb_finish(&mb, "tornado");
    }
    if (mb_begin(&mb, a, 2.0f)) { /* leaves, planks and pebbles whirling along in it */
        static const u32 col[4] = {0x4a9a3a, 0x8a5a30, 0x9a9a94, 0x6a3a18};
        for (int k = 0; k < BITS; k++) {
            f32 an = k * 2.4f, r = 0.75f + 0.3f * (f32)(k % 3) / 2.0f, y = (f32)k / BITS, s = 0.028f + 0.018f * (f32)(k % 2);
            Vec3 c = v3(cosf(an) * r, y, sinf(an) * r);
            mb_box(&mb, v3(c.x - s * 1.8f, c.y - s * 0.6f, c.z - s), v3(c.x + s * 1.8f, c.y + s * 0.6f, c.z + s), col[k & 3]);
        }
        T.bits = mb_finish(&mb, "tornado bits");
    }
    if (mb_begin(&mb, a, 2.0f)) { /* the clock: a rim, twelve marks (flat, radius 1) */
        for (int k = 0; k < 24; k++) {
            f32 a0 = 6.2831853f * k / 24, a1 = 6.2831853f * (k + 1) / 24;
            mb_quad(&mb, v3(cosf(a0) * 0.9f, 0, sinf(a0) * 0.9f), v3(cosf(a1) * 0.9f, 0, sinf(a1) * 0.9f), v3(cosf(a1), 0, sinf(a1)), v3(cosf(a0), 0, sinf(a0)), 0x7ad8ff, 1.0f);
            mb_quad(&mb, v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(cosf(a1) * 0.9f, 0, sinf(a1) * 0.9f), v3(cosf(a0) * 0.9f, 0, sinf(a0) * 0.9f), 0x7ad8ff, 1.0f);
            if (k & 1) continue;
            f32 r = k % 6 ? 0.76f : 0.66f, w = k % 6 ? 0.025f : 0.045f, c = cosf(a0), s = sinf(a0);
            Vec3 q[4] = {v3(c * r - s * w, 0, s * r + c * w), v3(c * 0.86f - s * w, 0, s * 0.86f + c * w), v3(c * 0.86f + s * w, 0, s * 0.86f - c * w), v3(c * r + s * w, 0, s * r - c * w)};
            mb_quad(&mb, q[0], q[1], q[2], q[3], 0xffffff, 1.0f), mb_quad(&mb, q[3], q[2], q[1], q[0], 0xffffff, 1.0f);
        }
        T.dial = mb_finish(&mb, "slow time clock");
    }
    if (mb_begin(&mb, a, 2.0f)) { /* its hand, along x */
        mb_box(&mb, v3(-0.12f, -0.01f, -0.045f), v3(0.8f, 0.01f, 0.045f), 0xffe060);
        T.hand = mb_finish(&mb, "slow time hand");
    }
}

static void blow(Play *p, f32 dt) {
    World *w = p->w;
    Peds *ps = p->peds;
    int car = p->pl->in_car;
    Vec3 c = car ? p->pl->car.pos : p->pl->hero.pos;
    f32 r = car ? TORNADO_CAR_R : TORNADO_R;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active) continue;
        Vec3 d = v3_sub(pd->a.pos, c);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z);
        if (dl > r || d.y > 9.0f || d.y < -5.0f) continue;
        if (world_raycast(w, v3_add(c, v3(0, 2.5f, 0)), v3_add(pd->a.pos, v3(0, 2.5f, 0))) < 0.98f) continue; /* (behind a wall: no wind) */
        Vec3 o = dl > 0.1f ? v3(d.x / dl, 0, d.z / dl) : v3(1, 0, 0);
        o = v3_norm(v3(o.x - 0.45f * o.z, 0, o.z + 0.45f * o.x)); /* (flung off sideways, the way it spins) */
        int hit = peds_blow(ps, i, w, o, 27.0f, 24.0f, dt);
        if (hit == 1) {
            T.nped++;
            if (p->sfx->swish) snd_play(p->sfx->swish, 0.8f, 0.8f, 0, 0);
            if (TESTENV("BRW_LOGTORNADO")) LOG("tornado: threw ped %d (hp %d, %.1f away)", i, pd->hp, dl);
        }
    }
    Traffic *tr = p->traffic;
    for (int k = 0; k < tr->n; k++) {
        TrafficCar *t = &tr->cars[k];
        if (!t->active || t->hp <= 0 || t->boff.y > 0.3f || t->bvel.y > 1.0f) continue;
        Vec3 d = v3_sub(v3_add(t->pos, t->boff), c);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (dl > TORNADO_CAR_R || fabsf(d.y) > 6.0f) continue;
        f32 m = t->tank ? 0.35f : 1.0f; /* (a tank is heavy) */
        t->bvel = v3(d.x / dl * 70.0f * m, 21.0f * m, d.z / dl * 70.0f * m);
        t->bspin = (k & 1 ? 9.0f : -9.0f) * m;
        t->speed = 0, t->stun = MAX(t->stun, 1.6f);
        T.ncar++;
        if (p->sfx->hitcar) snd_play(p->sfx->hitcar, 0.6f, 0.8f, 0, 0);
        if (TESTENV("BRW_LOGTORNADO")) LOG("tornado: threw car %d (hp %d, %.1f away)", k, t->hp, dl);
    }
    police_push(w, c, TORNADO_CAR_R, dt);
    if ((T.prop_t -= dt) <= 0) { /* the bins, crates, lamp posts */
        T.prop_t = 0.1f;
        for (int b = 0; b < w->nbrk; b++) {
            Vec3 d = v3_sub(w->brk[b].p, c);
            if (d.x * d.x + d.z * d.z > (r - 2.0f) * (r - 2.0f) || d.y > 14.0f || d.y < -6.0f) continue;
            f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
            if (smash_prop(w, b, v3_norm(v3(d.x / dl, 0.8f, d.z / dl)), 34.0f)) T.nprop++;
        }
    }
}

void tornado_update(Play *p, f32 dt) {
    Combat *c = p->cmb;
    int can = p->have_hero && c->dead_t <= 0 && !c->in_menu && !c->title && !giga_active() && !p->pl->swimming;
    int sel = c->power == PU_TORNADO && can;
    int on = sel && combat_power_on(c);
    f32 was = T.k;
    T.k = CLAMP(T.k + (on ? 2.2f : -1.6f) * dt, 0.0f, 1.0f);
    T.rest = CLAMP(T.rest + (sel && !on && T.k < 0.3f ? 3.0f : -4.0f) * dt, 0.0f, 1.0f);
    T.clock = CLAMP(T.clock + (can && c->power == PU_SLOW && !combat_power_on(c) ? 3.0f : -4.0f) * dt, 0.0f, 1.0f);
    T.turn = fmodf(T.turn + 9.5f * dt, 6.2831853f * 40.0f);
    if (on && was <= 0 && TESTENV("BRW_LOGTORNADO")) LOG("tornado: on at frame %d", p->frame);
    if (!on && was > 0 && T.k <= 0 && TESTENV("BRW_LOGTORNADO"))
        LOG("tornado: off at frame %d (%d people, %d cars, %d props so far)", p->frame, T.nped, T.ncar, T.nprop);
    if (T.k > 0.01f && T.wind) {
        if (T.ch < 0 || !snd_playing(T.ch)) T.ch = snd_play(T.wind, 0.9f * T.k, 0.7f + 0.3f * T.k, 0, 1);
        else snd_set(T.ch, 0.9f * T.k, 0.7f + 0.3f * T.k, 0);
    } else if (T.ch >= 0) snd_stop(T.ch), T.ch = -1;
    if (on && T.k > 0.35f) blow(p, dt);
}

static void feet_draw(const Play *p) { /* resting: small, no wind, nobody is thrown */
    int car = p->pl->in_car;
    Vec3 c = car ? p->pl->car.pos : p->pl->hero.pos;
    if (T.rest > 0.02f && T.ring) {
        f32 s = (car ? 3.6f : 1.35f) * T.rest, H = (car ? 1.9f : 1.7f) * T.rest;
        r_depth_write(0);
        for (int k = 0; k < 3; k++) {
            f32 u = k * 0.5f, r = s * (0.7f + 0.5f * u), a = T.turn * (1.2f - 0.4f * u) + k * 1.7f, cs = cosf(a) * r, sn = sinf(a) * r, h = H * 0.5f;
            Mat4 m = {{cs, 0, -sn, 0, 0, h, 0, 0, sn, 0, cs, 0, c.x, c.y + 0.1f + H * u * 0.7f, c.z, 1}};
            r_draw_model(T.ring, &m);
        }
        r_depth_write(1);
    }
    if (T.clock > 0.02f && T.dial && T.hand) {
        f32 r = (car ? 4.8f : 1.7f) * T.clock, a = -T.turn * 0.12f, cs = cosf(a) * r, sn = sinf(a) * r, y = c.y + 0.85f;
        Mat4 m = {{r, 0, 0, 0, 0, 1, 0, 0, 0, 0, r, 0, c.x, y, c.z, 1}}, h = {{cs, 0, -sn, 0, 0, 1, 0, 0, sn, 0, cs, 0, c.x, y + 0.03f, c.z, 1}};
        r_draw_model(T.dial, &m), r_draw_model(T.hand, &h);
    }
}

static void whirl(Vec3 c, f32 s, f32 tk, f32 turn, int rings) { /* (depth writes off for the air) */
    f32 H = 11.0f * (0.45f + 0.55f * s) * tk;
    if (T.bits) { /* (solid: before the see-through air) */
        f32 a = turn * 0.8f, cs = cosf(a), sn = sinf(a), r = 4.4f * s * tk;
        Mat4 m = {{cs * r, 0, -sn * r, 0, 0, H * 0.9f, 0, 0, sn * r, 0, cs * r, 0, c.x, c.y + 0.6f, c.z, 1}};
        r_draw_model(T.bits, &m);
    }
    r_depth_write(0);
    for (int k = 0; k < rings; k++) { /* narrow at the ground, wide at the top; every ring at its own speed, the whole swaying */
        f32 u = (f32)k / (f32)(rings - 1), r = (2.0f + 3.9f * powf(u, 1.3f)) * s * (0.4f + 0.6f * tk), a = turn * (1.25f - 0.5f * u) + k * 1.7f;
        f32 cs = cosf(a) * r, sn = sinf(a) * r, h = H / (f32)rings * 1.45f, sway = 0.55f * s * u;
        Mat4 m = {{cs, 0, -sn, 0, 0, h, 0, 0, sn, 0, cs, 0, c.x + sway * sinf(turn * 0.5f + u * 3.0f), c.y + 0.1f + H * u * 0.86f, c.z + sway * cosf(turn * 0.43f + u * 3.0f), 1}};
        r_draw_model(T.ring, &m);
    }
    r_depth_write(1);
}

/* somebody on the street with a tornado of his own (shopping.c) */
void tornado_npc_draw(Vec3 c, f32 k) {
    if (k > 0.02f && T.ring) whirl(c, 0.9f, k, T.turn + c.x * 0.1f, 5);
}
int tornado_npc_blow(Play *p, int who, f32 dt) { /* the people on the street round him - not Redbeard, nor whoever has a job to do */
    Peds *ps = p->peds;
    Vec3 c = ps->p[who].a.pos;
    int n = 0;
    for (int i = 0; i < MAX_STREET; i++) {
        if (i == who || !peds_calm_walker(ps, i) || ps->p[i].tq) continue;
        Vec3 d = v3_sub(ps->p[i].a.pos, c);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z);
        if (dl > TORNADO_NPC_R || fabsf(d.y) > 6.0f) continue;
        if (world_raycast(p->w, v3_add(c, v3(0, 2.5f, 0)), v3_add(ps->p[i].a.pos, v3(0, 2.5f, 0))) < 0.98f) continue;
        Vec3 o = dl > 0.1f ? v3(d.x / dl, 0, d.z / dl) : v3(1, 0, 0);
        n += peds_blow(ps, i, p->w, v3_norm(v3(o.x - 0.45f * o.z, 0, o.z + 0.45f * o.x)), 20.0f, 20.0f, dt) == 1;
    }
    return n;
}

void tornado_draw(const Play *p) {
    feet_draw(p);
    if (T.k < 0.02f || !T.ring) return;
    whirl(p->pl->in_car ? p->pl->car.pos : p->pl->hero.pos, p->pl->in_car ? 2.7f : 1.8f, T.k, T.turn, RINGS);
}
