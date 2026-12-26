/* Ben Gunn: hired, he throws big cheeses that leave a slowing cheese puddle (see gunn.h) */
#include "lang.h"
#include "gunn.h"
#include "speech.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../audio/voicebank.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NPOOL 3
static struct {
    Model *pool, *wheel;
    struct { Vec3 p, v; f32 t, spin, yaw; int on; } fly; /* the cheese in the air */
    struct { Vec3 p; f32 t, gx, gz, depth; } pool_at[NPOOL];
    f32 cool;
} G;

static f32 d2(Vec3 a, Vec3 b) { f32 x = a.x - b.x, z = a.z - b.z; return x * x + z * z; }

void gunn_init(Arena *a) {
    memset(&G, 0, sizeof G);
    G.cool = 2.0f;
    MeshBuilder mb;
    mb_begin(&mb, a, 1.6f); /* the puddle: the slime gun's shape (a low dome, sides down into the ground), cheese yellow */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 14; k++) {
        f32 a0 = 6.2831853f * k / 14, a1 = 6.2831853f * (k + 1) / 14;
        f32 r0 = 0.88f + 0.12f * sinf(k * 2.3f), r1 = 0.88f + 0.12f * sinf((k + 1) * 2.3f);
        if (k == 13) r1 = 0.88f;
        Vec3 top[4] = {v3(0, 0.3f, 0), v3(cosf(a0) * r0, 0, sinf(a0) * r0), v3(cosf(a1) * r1, 0, sinf(a1) * r1), v3(0, 0.3f, 0)};
        u32 tc[4] = {0xe8ffe060, 0xd8f0c020, 0xd8f0c020, 0xe8ffe060};
        f32 uv[8] = {0};
        mb_quad4(&mb, top, uv, tc);
        Vec3 side[4] = {v3(cosf(a0) * r0, 0, sinf(a0) * r0), v3(cosf(a0) * r0 * 0.96f, -1.0f, sinf(a0) * r0 * 0.96f),
                        v3(cosf(a1) * r1 * 0.96f, -1.0f, sinf(a1) * r1 * 0.96f), v3(cosf(a1) * r1, 0, sinf(a1) * r1)};
        u32 sc[4] = {0xd8e0b018, 0xd8a07810, 0xd8a07810, 0xd8e0b018};
        mb_quad4(&mb, side, uv, sc);
    }
    G.pool = mb_finish(&mb, "cheese puddle");
    mb_begin(&mb, a, 2.0f); /* the cheese: a big yellow wheel standing on edge (its axis z), a wedge cut out of it, holes all over */
    const f32 R = 1.35f, H = 0.55f, uv0[8] = {0};
    const int NS = 16, CUT = 2;
    for (int k = CUT; k < NS; k++) {
        f32 a0 = 6.2831853f * k / NS, a1 = 6.2831853f * (k + 1) / NS;
        Vec3 p0 = v3(cosf(a0) * R, sinf(a0) * R, H), p1 = v3(cosf(a1) * R, sinf(a1) * R, H), q0 = p0, q1 = p1;
        q0.z = q1.z = -H;
        u32 face[3] = {0xffe860, 0xffd830, 0xffd830}, rind[4] = {0xf0a818, 0xf0a818, 0xffc028, 0xffc028};
        Vec3 f[3] = {v3(0, 0, H), p0, p1}, b[3] = {v3(0, 0, -H), q1, q0}, e[4] = {q0, q1, p1, p0};
        mb_tri(&mb, f, uv0, face);
        mb_tri(&mb, b, uv0, face);
        mb_quad4(&mb, e, uv0, rind);
    }
    for (int s = 0; s < 2; s++) { /* the cut's two sides */
        f32 an = 6.2831853f * (s ? CUT : NS) / NS;
        Vec3 o = v3(cosf(an) * R, sinf(an) * R, 0), c[4] = {v3(0, 0, -H), v3(o.x, o.y, -H), v3(o.x, o.y, H), v3(0, 0, H)};
        if (!s) { Vec3 t = c[0]; c[0] = c[3], c[3] = t, t = c[1], c[1] = c[2], c[2] = t; }
        u32 cc[4] = {0xfff0a0, 0xfff0a0, 0xffe878, 0xffe878};
        mb_quad4(&mb, c, uv0, cc);
    }
    static const f32 hole[6][3] = {{-0.55f, 0.45f, 0.27f}, {0.1f, 0.95f, 0.16f}, {-0.85f, -0.35f, 0.19f}, {-0.05f, -0.6f, 0.3f}, {0.7f, -0.55f, 0.2f}, {-0.2f, 0.0f, 0.13f}};
    for (int k = 0; k < 6; k++)
        for (int s = -1; s <= 1; s += 2)
            for (int q = 0; q < 6; q++) {
                f32 a0 = 1.0471976f * q, a1 = a0 + 1.0471976f, r = hole[k][2], z = s * (H + 0.03f);
                Vec3 m = v3(hole[k][0], hole[k][1], z), p0 = v3_add(m, v3(cosf(a0) * r, sinf(a0) * r, 0)), p1 = v3_add(m, v3(cosf(a1) * r, sinf(a1) * r, 0));
                Vec3 t[3] = {m, s > 0 ? p0 : p1, s > 0 ? p1 : p0};
                u32 tc[3] = {0xb87808, 0xd89818, 0xd89818};
                mb_tri(&mb, t, uv0, tc);
            }
    G.wheel = mb_finish(&mb, "cheese");
}

static int gunn_slot(const Play *p) { /* the hired Ben Gunn, alive - or -1 */
    Peds *ps = p->peds;
    int g = ps->gunn_hired - 1;
    if (g >= 0 && (!ps->p[g].active || !ps->p[g].gunn)) ps->gunn_hired = 0, g = -1; /* (gone somehow: back on his island) */
    if (g >= 0 && (ps->p[g].state == PED_DEAD || ps->p[g].hp <= 0)) g = -1;
    return g;
}

static int is_foe(const Peds *ps, int k) { /* (as the soldiers choose: who is after Redbeard or his friends) */
    const Ped *o = &ps->p[k];
    if (!o->active || o->merc || o->gunn || o->state != PED_WALK || o->frozen_t > 0 || o->slimed_t > 0 || o->nohurt) return 0;
    return !o->pal && (o->hostile || o->brawl_t > 0 || o->berserk || PED_EVENT_FOE(o) || (o->hero_foe_t > 0 && !peds_loyal(ps, k)));
}

static void land(Play *p, Vec3 at) { /* a puddle where the cheese fell (the slime gun's fit to the ground: the plane over 5 x 5 points) */
    const World *w = p->w;
    GroundHit g;
    if (!world_ground(w, at.x, at.z, at.y + 1.0f, &g)) return;
    int s = 0;
    for (int k = 1; k < NPOOL; k++) if (G.pool_at[k].t < G.pool_at[s].t) s = k;
    f32 o = GUNN_POOL_R * 0.45f, hs[25], sx = 0, sz = 0, sxx = 0, szz = 0, mean = 0, rmax = -1e9f, rmin = 1e9f;
    for (int iz = 0; iz < 5; iz++)
        for (int ix = 0; ix < 5; ix++) {
            f32 dx = (ix - 2) * o, dz = (iz - 2) * o, h = g.y;
            GroundHit q;
            if (world_ground(w, at.x + dx, at.z + dz, g.y + 2.5f, &q) && q.y > g.y - 6.0f) h = q.y; /* (the ground only - not market stalls
                                                                                                     * and roofs in it: they poke through) */
            hs[iz * 5 + ix] = h, mean += h;
            sx += h * dx, sz += h * dz, sxx += dx * dx, szz += dz * dz;
        }
    mean /= 25.0f;
    f32 gx = CLAMP(sx / sxx, -0.6f, 0.6f), gz = CLAMP(sz / szz, -0.6f, 0.6f);
    for (int iz = 0; iz < 5; iz++)
        for (int ix = 0; ix < 5; ix++) {
            f32 r = hs[iz * 5 + ix] - (mean + gx * (ix - 2) * o + gz * (iz - 2) * o);
            rmax = MAX(rmax, r), rmin = MIN(rmin, r);
        }
    G.pool_at[s].p = v3(at.x, mean + MIN(rmax, 0.8f) + 0.35f, at.z);
    G.pool_at[s].gx = gx, G.pool_at[s].gz = gz;
    G.pool_at[s].depth = CLAMP(rmax - rmin + 1.2f, 1.2f, 5.0f);
    G.pool_at[s].t = GUNN_POOL_T;
    if (TESTENV("BRW_LOGGUNN")) LOG("gunn: cheese puddle at %.0f %.1f %.0f", at.x, G.pool_at[s].p.y, at.z);
}

int gunn_pool_at(Vec3 q) {
    for (int k = 0; k < NPOOL; k++)
        if (G.pool_at[k].t > 0 && d2(q, G.pool_at[k].p) < GUNN_POOL_R * GUNN_POOL_R && fabsf(q.y - G.pool_at[k].p.y) < 5.0f) return 1;
    return 0;
}

void gunn_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    if (TESTENV("BRW_GUNN") && !ps->gunn_hired) { /* test: "x,z" - hire him on his island (start there: BRW_SPAWN=-1620,-505), then both to x,z */
        int gi = peds_gunn(ps);
        if (gi >= 0 && p->frame >= 30 && peds_hire_gunn(ps, gi) >= 0) LOG("gunn test: hired at frame %d", p->frame);
    }
    if (TESTENV("BRW_GUNN") && p->frame == 50 && ps->gunn_hired) {
        f32 x = 0, z = 0;
        sscanf(TESTENV("BRW_GUNN"), "%f,%f", &x, &z);
        GroundHit h;
        Vec3 at = v3(x, 50, z);
        if (world_ground(p->w, x, z, 200.0f, &h)) at.y = h.y + 0.3f;
        p->pl->hero.pos = at, p->pl->hero.vel = v3(0, 0, 0), p->pl->cam_snap = 1;
        ps->p[ps->gunn_hired - 1].a.pos = v3_add(at, v3(3, 0, 0));
        LOG("gunn test: both at %.0f %.0f", x, z);
    }
    int g = gunn_slot(p);
    if (G.fly.on) { /* the cheese in the air: an arc, spinning */
        G.fly.t += dt;
        G.fly.v.y -= 30.0f * dt;
        G.fly.p = v3_add(G.fly.p, v3_scale(G.fly.v, dt));
        G.fly.spin += dt * 9.0f;
        GroundHit h;
        if (G.fly.t > 3.0f || (G.fly.v.y < 0 && world_ground(p->w, G.fly.p.x, G.fly.p.z, G.fly.p.y + 2.0f, &h) && G.fly.p.y <= h.y + 0.3f)) {
            G.fly.on = 0;
            land(p, G.fly.p);
        }
    }
    if (g >= 0 && (G.cool -= dt) <= 0) { /* a cheese at the nearest enemy */
        Ped *gp = &ps->p[g];
        int tgt = -1;
        f32 bd = GUNN_RANGE * GUNN_RANGE;
        for (int k = 0; k < MAX_PEDS; k++) {
            if (!is_foe(ps, k) || gunn_pool_at(ps->p[k].a.pos)) continue; /* (already in the cheese: the next one) */
            f32 d = d2(ps->p[k].a.pos, gp->a.pos);
            if (d < bd && fabsf(ps->p[k].a.pos.y - gp->a.pos.y) < 15.0f) bd = d, tgt = k;
        }
        G.cool = 0.4f; /* (nobody: look again soon) */
        if (tgt >= 0) {
            Vec3 from = v3_add(gp->a.pos, v3(0, 2.8f, 0)), to = ps->p[tgt].a.pos;
            Vec3 d = v3_sub(to, from);
            f32 T = CLAMP(sqrtf(bd) / 22.0f, 0.6f, 1.4f);
            G.fly.on = 1, G.fly.t = 0, G.fly.p = from, G.fly.spin = 0;
            G.fly.v = v3(d.x / T, (d.y + 15.0f * T * T) / T, d.z / T);
            G.fly.yaw = atan2f(-d.z, d.x);
            gp->a.yaw = G.fly.yaw;
            gp->a.punch = 1.0f; /* (the throwing arm) */
            G.cool = GUNN_COOL;
            Sfx *x = p->sfx;
            if (x->nvo[VG_GUN][1]) { /* "Spis min ost!" */
                f32 l = sqrtf(d2(gp->a.pos, p->me));
                const Sound *ln = l < 45.0f ? vb_pick(x->vo[VG_GUN][1], (u32)(p->now * 13.0)) : NULL;
                if (ln) speech_say(x, ln, 1.3f * 3.9f * powf(1.0f - l / 45.0f, 1.2f), 1.0f, 0, g, 1);
            }
            if (TESTENV("BRW_LOGGUNN")) LOG("gunn: a cheese at ped %d (%.0f away)", tgt, sqrtf(bd));
        }
    }
    int n = 0;
    for (int k = 0; k < NPOOL; k++) {
        if (G.pool_at[k].t <= 0) continue;
        G.pool_at[k].t -= dt;
        for (int i = 0; i < MAX_PEDS; i++) { /* everyone in it who is not on his side: half speed (Ped.cheese_t, peds_update) */
            Ped *pd = &ps->p[i];
            if (!pd->active || pd->merc || pd->gunn || pd->state == PED_DEAD || peds_loyal(ps, i)) continue;
            Vec3 q = pd->a.pos;
            if (d2(q, G.pool_at[k].p) >= GUNN_POOL_R * GUNN_POOL_R || fabsf(q.y - G.pool_at[k].p.y) >= 5.0f || pd->nohurt) continue;
            pd->cheese_t = 0.3f, n++;
            if ((pd->cheese_hurt += dt * GUNN_HURT) >= 1.0f) { /* (a whole one gathered: 1 off, no push) */
                pd->cheese_hurt -= 1.0f;
                if (pd->state == PED_WALK && pd->hp > 0) peds_hurt(ps, i, 1, v3(0, 0, 0), 0.0f);
            }
        }
    }
    if (TESTENV("BRW_LOGGUNN") && p->frame % 60 == 0) LOG("gunn: Ben Gunn %d, %d slowed in the cheese", g, n);
    if (TESTENV("BRW_GUNN_BURN") && g >= 0) { /* test: he catches fire at this frame - he lives and is clean again */
        int f0 = atoi(TESTENV("BRW_GUNN_BURN"));
        if (p->frame == f0) peds_ignite(p->peds, g);
        if (p->frame == f0 + 10 || p->frame == f0 + 260) LOG("gunn test: burnt, hp %d tint %06x", p->peds->p[g].hp, (unsigned)p->peds->p[g].a.tint);
    }
}

void gunn_draw(const Play *p) {
    (void)p;
    for (int k = 0; k < NPOOL && G.pool; k++) { /* the puddles (shrinking away at the end) */
        if (G.pool_at[k].t <= 0) continue;
        f32 r = GUNN_POOL_R * MIN(1.0f, G.pool_at[k].t / 2.0f) * MIN(1.0f, (GUNN_POOL_T - G.pool_at[k].t) * 4.0f + 0.3f);
        f32 dy = G.pool_at[k].depth > 0 ? G.pool_at[k].depth : 1.2f;
        Mat4 m = {{r, r * G.pool_at[k].gx, 0, 0, 0, dy, 0, 0, 0, r * G.pool_at[k].gz, r, 0, G.pool_at[k].p.x, G.pool_at[k].p.y, G.pool_at[k].p.z, 1}};
        r_draw_model(G.pool, &m);
    }
    if (G.fly.on && G.wheel) {
        f32 cs = cosf(G.fly.spin), ss = sinf(G.fly.spin), cy = cosf(G.fly.yaw), sy = sinf(G.fly.yaw);
        Vec3 q = G.fly.p;
        Mat4 m = {{cs * cy, ss, -cs * sy, 0, -ss * cy, cs, ss * sy, 0, sy, 0, cy, 0, q.x, q.y, q.z, 1}};
        r_draw_model(G.wheel, &m);
    }
}

/* ---- hiring him on his island ---- */
static int gunn_near(const Play *p) {
    if (p->pl->in_car || !p->have_hero || p->peds->gunn_hired) return -1;
    int gi = peds_gunn(p->peds);
    if (gi < 0) return -1;
    const Vec3 a = p->peds->p[gi].a.pos, b = p->pl->hero.pos;
    return d2(a, b) < 7.5f * 7.5f && fabsf(a.y - b.y) < 3.0f ? gi : -1;
}

int gunn_try_hire(Play *p) {
    int gi = gunn_near(p);
    if (TESTENV("BRW_LOGGUNN")) { int g0 = peds_gunn(p->peds); LOG("gunn: {X} - Ben Gunn %d near %d (%.1f away), hired %d", g0, gi, g0 >= 0 ? sqrtf(d2(p->peds->p[g0].a.pos, p->pl->hero.pos)) : -1.0f, p->peds->gunn_hired); }
    if (gi < 0) return 0;
    Combat *c = p->cmb;
    if (c->gold < GUNN_PRICE) {
        snprintf(c->msg, sizeof c->msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), GUNN_PRICE - c->gold);
        c->msg_t = 2.0f;
        if (p->sfx->cancel) snd_play(p->sfx->cancel, 1.0f, 1.0f, 0, 0);
        return 1;
    }
    int s = peds_hire_gunn(p->peds, gi);
    if (s < 0) return 1;
    c->gold -= GUNN_PRICE;
    snprintf(c->msg, sizeof c->msg, "[STAR][OK] BEN GUNN IS WITH YOU!");
    c->msg_t = 3.0f;
    if (p->sfx->magic) snd_play(p->sfx->magic, 1.0f, 1.0f, 0, 0);
    G.cool = 1.5f;
    LOG("gunn: Ben Gunn hired (slot %d) for %d gold", s, GUNN_PRICE);
    return 1;
}

const char *gunn_hint(const Play *p) {
    static char t[160];
    if (gunn_near(p) < 0) return NULL;
    snprintf(t, sizeof t, T("[STAR] PRESS {X}: HIRE BEN GUNN [GOLD] %d"), GUNN_PRICE);
    return t;
}
