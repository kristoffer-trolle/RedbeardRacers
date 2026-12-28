/* Zombies - see zombie.h; how one walks and bites: peds.c zombie_walk */
#include "zombie.h"
#include "atmos.h"
#include "speech.h"
#include "../audio/audio.h"
#include "../platform/platform.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__3DS__) && !defined(BRW_N3DS)
#define ZFIGS 9       /* this many as figures at the most, the rest as numbers */
#define ZEYES 30.0f   /* the eyes glow this near */
#else
#define ZFIGS (16 + ZOMBIE_SLOTS)
#define ZEYES 70.0f
#endif
#define ZFAR 165.0f   /* further from him than this: a number */
#define ZNEAR 118.0f
#define ZSPREAD 40.0f /* seconds between two bites out there */
#define ZBASE 125.0f  /* the far ones keep this far from the pirates' base */
#define EAT_T 3.2f    /* in the car */
#define EMPTY_T 40.0f /* the car stands there afterwards */
#define SHUT_WAIT 120.0f /* a shop: so long after its zombie is gone a new seller comes (peds.c SELLER_WAIT) */

typedef struct { Vec3 pos, home, goal; int hp, zpost; u8 serve; } ZFar; /* home: where he left it (or its shop) - it stays about there, for him to find again */
static ZFar F[ZOMBIES_MAX];
static int nF;
static struct { int car; f32 t; ZFar z; } E[3]; /* in a car, eating (car -1: free) */
static f32 g_grow, g_groan, g_car_cd, g_look, g_back;
static int g_hello;

void zombie_init(void) {
    nF = 0, g_grow = ZSPREAD, g_groan = 2, g_car_cd = g_look = g_back = 0, g_hello = 0;
    for (int k = 0; k < 3; k++) E[k].car = -1;
}

int zombie_max(void) {
    const char *t = TESTENV("BRW_ZOMBIE_MAX"); /* test: as few as on the consoles */
    return t ? CLAMP(atoi(t), 1, ZOMBIES_MAX) : ZOMBIES_MAX;
}
int zombie_far_n(void) { return nF; }
Vec3 zombie_far_at(int k) { return F[k].pos; }
void zombie_far_kill(Peds *ps, int k) {
    if (k < 0 || k >= nF) return;
    F[k] = F[--nF];
    ps->nzombie = MAX(0, ps->nzombie - 1);
}

static int near_base(const World *w, Vec3 p) { return v3_dist2_xz(p, w->base_c) < ZBASE * ZBASE; }
static ZFar keep(const Ped *pd) {
    ZFar z = {pd->a.pos, pd->zserve ? pd->home : pd->a.pos, pd->a.pos, pd->hp, pd->zpost, pd->zserve};
    return z;
}
static int back_to_life(Peds *ps, const ZFar *z, Vec3 at, f32 yaw) { /* a number becomes a figure */
    int s = peds_spawn_zombie(ps, at, yaw, 0);
    if (s < 0) return -1;
    ps->p[s].hp = z->hp, ps->p[s].zpost = z->zpost, ps->p[s].zserve = z->serve;
    if (z->serve) ps->p[s].home = z->home;
    return s;
}
static Vec3 stroll(const World *w, Vec3 from) { /* somewhere on the pavements, not near the base */
    for (int t = 0; t < 14; t++) {
        Vec3 q = w->walk[(int)play_rnd(0, (f32)w->nwalk - 0.01f)];
        f32 d = v3_dist2_xz(q, from);
        if (d > 30.0f * 30.0f && d < 260.0f * 260.0f && fabsf(q.y - from.y) < 60.0f && !near_base(w, q)) return q;
    }
    return from;
}

static Vec3 roam(const World *w, Vec3 home) { /* a pavement near where it was left */
    f32 an = play_rnd(0, 6.28f), r = play_rnd(10.0f, 60.0f), bd = 1e18f;
    Vec3 q = v3_add(home, v3(cosf(an) * r, 0, sinf(an) * r)), at = home;
    for (int i = 0; i < w->nwalk; i++) {
        f32 d = v3_dist2_xz(w->walk[i], q);
        if (d < bd && fabsf(w->walk[i].y - home.y) < 60.0f) bd = d, at = w->walk[i];
    }
    return near_base(w, at) || v3_dist2_xz(at, home) > 80.0f * 80.0f ? home : at;
}

static void drop_furthest(Play *p, int far) { /* the zombie furthest from Redbeard is gone (to make room for a new one); far 0: a figure */
    Peds *ps = p->peds;
    f32 bd = -1;
    int best = -1;
    for (int i = 0; i < MAX_PEDS + (far ? nF : 0); i++) {
        if (i < MAX_PEDS && (!ps->p[i].active || !ps->p[i].zombie || ps->p[i].hp <= 0 || ps->p[i].state == PED_DEAD)) continue;
        f32 d = v3_dist2_xz(i < MAX_PEDS ? ps->p[i].a.pos : F[i - MAX_PEDS].pos, p->me);
        if (d > bd) bd = d, best = i;
    }
    if (best < 0) return;
    if (best >= MAX_PEDS) zombie_far_kill(ps, best - MAX_PEDS);
    else ps->p[best].active = 0, ps->nzombie--;
    LOG("zombie: the furthest one gone, %.0f away", sqrtf(bd));
}

void zombie_rise(Play *p, Vec3 at, f32 yaw) {
    if (p->peds->nzombie >= zombie_max()) drop_furthest(p, 1);
    GroundHit g;
    if (world_ground(p->w, at.x, at.z, at.y + 4.0f, &g)) at.y = g.y;
    int s = peds_spawn_zombie(p->peds, at, yaw, 2.6f);
    if (s < 0) drop_furthest(p, 0), s = peds_spawn_zombie(p->peds, at, yaw, 2.6f); /* (no room for a figure: one of theirs) */
    if (s < 0) return;
    p->peds->nzombie++;
    const Sound *v = p->sfx->vo[VG_ZOM][0] ? vb_pick(p->sfx->vo[VG_ZOM][0], (u32)(p->now * 331.0)) : NULL;
    if (v) speech_say(p->sfx, v, 2.2f, 1.0f, 0, s, 1);
    combat_magic_size(p->cmb, v3_add(at, v3(0, 0.6f, 0)), 1.2f);
    if (!g_hello) {
        g_hello = 1;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, "[ZOMBIE][WARN] A ZOMBIE! IT BITES PEOPLE!");
        p->cmb->msg_t = 4.5f;
    }
    LOG("zombie: up out of the grave at %.0f %.0f (%d now)", at.x, at.z, p->peds->nzombie);
}

static int edible_car(const TrafficCar *c) {
    return c->active && c->on_lane && !c->resc && !c->patrol && !c->driver && !c->shot && !c->amb && !c->tank && !c->gov && !c->goal_on && c->eaten_t <= 0 && c->burn_t <= 0 && c->frozen_t <= 0 && c->skid_t <= 0 && c->hp > 0;
}

static void cars(Play *p, f32 dt) {
    Traffic *t = p->traffic;
    Peds *ps = p->peds;
    for (int k = 0; k < t->n; k++) {
        TrafficCar *c = &t->cars[k];
        if (c->eaten_t <= 0) continue;
        c->eaten_t -= dt, c->stun = MAX(c->stun, 0.5f);
        f32 d2 = v3_dist2_xz(c->pos, p->me);
        if (!c->active || d2 > 230.0f * 230.0f) c->eaten_t = 0; /* (out of sight: like any other again) */
    }
    for (int q = 0; q < 3; q++) {
        if (E[q].car < 0) continue;
        TrafficCar *c = &t->cars[E[q].car];
        Vec3 side = v3_cross(c->fwd, v3(0, 1, 0)), at = v3_add(c->pos, v3_scale(side, 4.2f));
        E[q].t -= dt;
        if (E[q].t > 0 && c->active && c->hp > 0) continue;
        int ate = c->active && c->hp > 0;
        back_to_life(ps, &E[q].z, at, atan2f(-side.z, side.x));
        int car = E[q].car;
        E[q].car = -1;
        if (ate && ps->nzombie < zombie_max()) { /* the driver, on the other side */
            c->eaten_t = EMPTY_T;
            peds_spawn_zombie(ps, v3_add(c->pos, v3_scale(side, -4.2f)), atan2f(side.z, -side.x), 0);
            ps->nzombie++;
            LOG("zombie: ate the driver of car %d at %.0f %.0f (%d now)", car, c->pos.x, c->pos.z, ps->nzombie);
        } else c->eaten_t = 0;
    }
    if ((g_look -= dt) > 0) return;
    g_look = 0.3f;
    g_car_cd -= 0.3f;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || !pd->zombie || pd->state != PED_WALK || pd->rise_t > 0 || pd->frozen_t > 0 || pd->slimed_t > 0) continue;
        pd->zgoal_on = 0;
        if (pd->zserve || g_car_cd > 0) continue;
        f32 bd = 30.0f * 30.0f;
        int best = -1;
        for (int k = 0; k < t->n; k++) {
            const TrafficCar *c = &t->cars[k];
            f32 d2 = v3_dist2_xz(c->pos, pd->a.pos);
            if (d2 < bd && (fabsf(c->speed) < 3.0f || (d2 < 12.0f * 12.0f && fabsf(c->speed) < 40.0f)) && fabsf(c->pos.y - pd->a.pos.y) < 5.0f && edible_car(c)) bd = d2, best = k;
        }
        if (best < 0) continue;
        pd->zgoal = t->cars[best].pos, pd->zgoal_on = 1;
        if (bd < 13.0f * 13.0f) t->cars[best].stun = MAX(t->cars[best].stun, 0.6f); /* (the driver is scared stiff) */
        if (bd > 6.0f * 6.0f) continue;
        for (int q = 0; q < 3; q++) /* in it goes */
            if (E[q].car < 0) {
                E[q].car = best, E[q].t = EAT_T, E[q].z = keep(pd);
                t->cars[best].eaten_t = EAT_T + 1.0f, t->cars[best].stun = 1.0f;
                pd->active = 0;
                g_car_cd = 9.0f;
                f32 near = CLAMP(1.0f - sqrtf(v3_dist2_xz(t->cars[best].pos, p->me)) / 70.0f, 0.0f, 1.0f), pan = play_pan_of(p, t->cars[best].pos);
                if (near > 0 && p->sfx->nfear) snd_play(p->sfx->fear[best % p->sfx->nfear], 1.6f * near, 0.95f, pan, 0);
                if (near > 0 && p->sfx->punch) snd_play(p->sfx->punch, near, 0.6f, pan, 0);
                break;
            }
        return;
    }
}

/* how many figures this machine manages: fewer when the frames get long, more again when they are short */
#define FIGS_MIN MIN(16, ZFIGS)
static int figures_max(f32 dt) {
    static f32 n = ZFIGS, avg = 1.0f / 60.0f;
    if (!ZOMBIE_SLOTS) return ZFIGS;
    avg += (CLAMP(dt, 0.0f, 0.1f) - avg) * 0.05f;
    if (avg > 1.0f / 52.0f) n -= 6.0f * dt;
    else if (avg < 1.0f / 57.0f) n += 1.0f * dt;
    n = CLAMP(n, (f32)FIGS_MIN, (f32)ZFIGS);
    return (int)n;
}

void zombie_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    const World *w = p->w;
    ps->zombie_max = zombie_max();
    const int zfigs = figures_max(dt);
    if (TESTENV("BRW_ZOMBIES") && p->frame == 40) /* test: so many round Redbeard */
        for (int k = 0, n = atoi(TESTENV("BRW_ZOMBIES")); k < n; k++) {
            f32 an = p->pl->hero.yaw + ((f32)k - (f32)(n - 1) * 0.5f) * 0.35f, r = TESTENV("BRW_ZOMBIE_R") ? (f32)atof(TESTENV("BRW_ZOMBIE_R")) : 14.0f;
            zombie_rise(p, v3_add(p->me, v3(cosf(an) * r, 0, -sinf(an) * r)), an + 3.14159f);
        }
    if (TESTENV("BRW_ZOMBIE_AT") && p->frame == 40) { /* test: one at x,z (,n: so many side by side) */
        f32 x = 0, z = 0;
        int n = 1;
        sscanf(TESTENV("BRW_ZOMBIE_AT"), "%f,%f,%d", &x, &z, &n);
        for (int k = 0; k < n; k++) zombie_rise(p, v3(x + (f32)k * 2.5f, p->me.y + 3.0f, z), 0);
    }
    if (TESTENV("BRW_ZOMBIES_FAR") && p->frame == 40) /* test: so many out in the town, as numbers */
        for (int k = 0, n = MIN(atoi(TESTENV("BRW_ZOMBIES_FAR")), zombie_max() - ps->nzombie); k < n; k++) {
            Vec3 at = stroll(w, p->me);
            F[nF++] = (ZFar){at, at, at, 4, 0, 0};
        }
    if (TESTENV("BRW_ZOMBIE_DIE") && p->frame == atoi(TESTENV("BRW_ZOMBIE_DIE"))) /* test: they all die */
        for (int i = 0; i < MAX_PEDS; i++)
            if (ps->p[i].active && ps->p[i].zombie) peds_hurt(ps, i, 99, v3(1, 0, 0), 3.0f);
    int figs = 0, far = -1, live = 0, town = 0, tfar = -1; /* (town: in the places of the living) */
    f32 fd = 0, td = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || !pd->zombie || pd->hp <= 0 || pd->state == PED_DEAD) continue;
        live++;
        if (pd->zserve && pd->zpost > 0) ps->post_wait[pd->zpost - 1] = SHUT_WAIT;
        if (pd->state != PED_WALK) continue;
        figs++;
        f32 d2 = v3_dist2_xz(pd->a.pos, p->me);
        if (fabsf(pd->a.pos.y - p->me.y) > 150.0f) d2 = 1e9f;
        if (d2 > fd) fd = d2, far = i;
        if (i < POST_END && (town++, d2 > td)) td = d2, tfar = i;
    }
    if (ZOMBIE_SLOTS && town > 16 && fd <= ZFAR * ZFAR && td > 55.0f * 55.0f) far = tfar, fd = 1e9f; /* (room for people to bite) */
    if (far >= 0 && (fd > ZFAR * ZFAR || (figs > zfigs && fd > (figs > zfigs + 6 ? 30.0f * 30.0f : 55.0f * 55.0f))) && nF < ZOMBIES_MAX) { /* (one a frame) */
        F[nF++] = keep(&ps->p[far]);
        ps->p[far].active = 0;
        figs--, live--;
    }
    for (int q = 0; q < 3; q++) live += E[q].car >= 0;
    ps->nzombie = live + nF;
    for (int k = 0; k < nF; k++) {
        ZFar *z = &F[k];
        if (z->serve && z->zpost > 0) ps->post_wait[z->zpost - 1] = SHUT_WAIT;
        else {
            Vec3 d = v3_sub(z->goal, z->pos);
            f32 l = sqrtf(d.x * d.x + d.z * d.z);
            if (l < 4.0f) z->goal = play_rnd(0, 1) < dt * 0.2f ? roam(w, z->home) : z->pos; /* (stands a while, then on) */
            else z->pos = v3_add(z->pos, v3_scale(d, MIN(1.0f, 4.0f * dt / l)));
        }
    }
    if (nF && figs < zfigs && (g_back -= dt) <= 0) { /* one that has come near him: a figure again, where he does not see it happen */
        g_back = 0.35f;
        static int turn;
        int k = turn = (turn + 1) % nF;
        for (int n = 1; n < nF && v3_dist2_xz(F[k].pos, p->me) >= ZNEAR * ZNEAR; n++) k = turn = (turn + 1) % nF; /* (the next one near him) */
        ZFar z = F[k];
        f32 d2 = v3_dist2_xz(z.pos, p->me);
        if (d2 < ZNEAR * ZNEAR && fabsf(z.pos.y - p->me.y) < 100.0f && w->nwalk) {
            Vec3 at = z.home;
            if (!z.serve) {
                f32 bd = 1e18f;
                for (int i = 0; i < w->nwalk; i++) { f32 q = v3_dist2_xz(w->walk[i], z.pos); if (q < bd && !near_base(w, w->walk[i])) bd = q, at = w->walk[i]; }
            }
            Vec3 d = v3_sub(at, p->me);
            f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
            int hidden = d.x * p->cam_fwd.x + d.z * p->cam_fwd.z < 0.2f * l || l > 85.0f || z.serve || world_raycast(w, v3_add(p->me, v3(0, 5.0f, 0)), v3_add(at, v3(0, 3.0f, 0))) < 0.95f;
            if (l > 28.0f && l < ZFAR - 10.0f && hidden && back_to_life(ps, &z, at, play_rnd(0, 6.28f)) >= 0) F[k] = F[--nF];
        }
    }
    if (nF && (g_grow -= dt) <= 0) { /* and out there they bite people as well */
        g_grow = ZOMBIES_MAX > 36 ? ZSPREAD * 20.0f / (20.0f + (f32)nF) : ZSPREAD; /* (room for a whole horde: the more, the faster) */
        if (ps->nzombie < zombie_max() && !ps->zombie_hunt) {
            ZFar z = F[(int)play_rnd(0, (f32)nF - 0.01f)];
            z.hp = 4, z.zpost = 0, z.serve = 0, z.goal = z.pos;
            F[nF++] = z, ps->nzombie++;
        }
    }
    cars(p, dt);
    if ((g_groan -= dt) <= 0) { /* one of the near ones says something */
        g_groan = play_rnd(2.5f, 5.0f);
        int pick = -1, seen = 0;
        for (int i = 0; i < MAX_PEDS; i++) {
            const Ped *pd = &ps->p[i];
            if (pd->active && pd->zombie && pd->state == PED_WALK && pd->hp > 0 && v3_dist2_xz(pd->a.pos, p->me) < 45.0f * 45.0f && play_rnd(0, (f32)++seen) < 1.0f) pick = i;
        }
        if (pick >= 0) {
            const Ped *pd = &ps->p[pick];
            VoiceSet *v = p->sfx->vo[VG_ZOM][pd->zfoe != 0];
            const Sound *s = v ? vb_pick(v, (u32)(p->now * 977.0)) : NULL;
            f32 d = sqrtf(v3_dist2_xz(pd->a.pos, p->me));
            if (s) speech_say(p->sfx, s, 2.2f * CLAMP(1.0f - d / 50.0f, 0.15f, 1.0f), play_rnd(0.92f, 1.06f), play_pan_of(p, pd->a.pos), pick, 0);
        }
    }
    if (TESTENV("BRW_LOGZOMBIE") && p->frame % 60 == 0) {
        LOG("zombie: %d (%d figures, %d far, in cars %d)", ps->nzombie, figs, nF, (E[0].car >= 0) + (E[1].car >= 0) + (E[2].car >= 0));
        for (int i = 0; i < MAX_PEDS; i++) {
            const Ped *pd = &ps->p[i];
            if (pd->active && pd->zombie && i % 4 == 0) {
                int k = traffic_nearest(p->traffic, pd->a.pos, 60.0f);
                if (k >= 0) { const TrafficCar *c = &p->traffic->cars[k]; LOG("  car %d: %.1f away, speed %.1f, edible %d lane %d hp %d", k, sqrtf(v3_dist2_xz(c->pos, pd->a.pos)), c->speed, edible_car(c), c->on_lane, c->hp); }
            }
            if (pd->active && pd->zombie) LOG("  z%d at %.1f %.1f state %d hp %d after %d car %d speed %.1f shop %d", i, pd->a.pos.x, pd->a.pos.z, pd->state, pd->hp, pd->zfoe, pd->zgoal_on, pd->a.speed, pd->zserve);
        }
    }
}

void zombie_glow(const Play *p) {
    if (!p->peds->nzombie) return;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *pd = &p->peds->p[i];
        Vec3 eye[2];
        if (!pd->active || !pd->zombie || v3_dist2_xz(pd->a.pos, p->eye) > ZEYES * ZEYES || !peds_zombie_eyes(p->peds, i, eye)) continue;
        for (int s = 0; s < 2; s++) atmos_rglow(eye[s], 0.42f, 1.0f, ZEYES + 20.0f), atmos_oglow(eye[s], 0.14f, 1.0f, ZEYES);
    }
}
