/* The ambulance and the police car that come for the zombies - see rescue.h */
#include "rescue.h"
#include "ambulance.h"
#include "atmos.h"
#include "carvis.h"
#include "outbreak.h"
#include "police.h"
#include "traffic.h"
#include "../audio/audio.h"
#include "../platform/platform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { R_IDLE, R_DRIVE, R_OUT, R_LEFT };
#define SEEN 3          /* so many zombies near Redbeard before one comes */
#define SEE_R 95.0f
#define WALK_R 200.0f   /* no road nearer than this: they run the rest of the way */
#define STOP_R 24.0f    /* it stops this near one */
#define DRIVE_T 75.0f   /* gives up */
#define BULLETS_T 9.0f  /* the officers shoot this long */
#define OUT_T 60.0f
#define EMPTY_T 45.0f   /* the empty car stands there */
#define COOL_T 60.0f
#define GONE_R 300.0f

static struct {
    int st, ti, armed, model, crew[2], screamed;
    f32 t, shot, look, cool, cruise;
    int ch;
} R[2];
static const int k_need[2] = {RESCUE_AMB, RESCUE_POL};
static const char *k_name[2] = {"ambulance", "police car"};

void rescue_init(void) {
    memset(R, 0, sizeof R);
    for (int q = 0; q < 2; q++) R[q].ti = R[q].crew[0] = R[q].crew[1] = R[q].ch = -1, R[q].armed = 1;
}

static int walking(const Ped *o) { return o->active && o->zombie && o->hp > 0 && o->state == PED_WALK && o->rise_t <= 0; }
/* the zombie nearest `from` (within r); n: how many there are in there */
static int nearest(const Peds *ps, Vec3 from, f32 r, int *n) {
    f32 bd = r * r;
    int best = -1, seen = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        if (!walking(&ps->p[i]) || fabsf(ps->p[i].a.pos.y - from.y) > 25.0f) continue;
        f32 d = v3_dist2_xz(ps->p[i].a.pos, from);
        seen += d < r * r;
        if (d < bd) bd = d, best = i;
    }
    if (n) *n = seen;
    return best;
}
static TrafficCar *car_of(Play *p, int q) {
    int ti = R[q].ti;
    return ti >= 0 && ti < p->traffic->n && p->traffic->cars[ti].resc == q + 1 ? &p->traffic->cars[ti] : NULL;
}
static void slot_back(int q, TrafficCar *c) { /* an ordinary car again */
    if (c) c->resc = 0, c->goal_on = c->arrived = 0, c->eaten_t = 0, c->model = R[q].model, c->cruise = R[q].cruise;
    R[q].ti = -1, R[q].st = R_IDLE, R[q].cool = COOL_T;
}

static int send(Play *p, int q, Vec3 to) {
    Traffic *t = p->traffic;
    int vis = q ? police_vis() : ambulance_vis(), best = -1;
    f32 bd = 0;
    if (vis < 0) return 0;
    for (int i = 0; i < t->n; i++) {
        const TrafficCar *c = &t->cars[i];
        if (!c->on_lane || c->patrol || c->driver || c->shot || c->burn_t > 0 || c->frozen_t > 0 || c->amb || c->gov || c->tank || c->resc || c->taxi || c->goal_on || c->eaten_t > 0) continue;
        if (c->road == p->w->ip_lroad || c->model == t->cr_model) continue;
        f32 d = v3_dist_xz(c->pos, p->me);
        if (d > bd) bd = d, best = i;
    }
    if (best < 0) return 0;
    Vec3 road = outbreak_by_road(p->w, to);
    TrafficCar was = t->cars[best];
    f32 off = v3_dist_xz(road, to);
    int ok = off <= WALK_R && (traffic_place_near(t, p->w, best, road, 80.0f, 260.0f, p->cam_fwd) || traffic_place_near(t, p->w, best, road, 60.0f, 420.0f, p->cam_fwd));
    if (!ok && TESTENV("BRW_LOGZOMBIE")) LOG("rescue: no way to %.0f %.0f (road %.0f %.0f, %.0f off)", to.x, to.z, road.x, road.z, off);
    if (!ok) return 0;
    TrafficCar *c = &t->cars[best];
    c->resc = (u8)(q + 1);
    if (!traffic_goto(t, p->w, best, road)) { *c = was; return 0; }
    R[q].ti = best, R[q].model = was.model, R[q].cruise = was.cruise;
    c->model = vis, c->hp = 4, c->cruise = 22.0f, c->hero_hit = 0;
    LOG("rescue: the %s comes from %.0f %.0f to the zombies at %.0f %.0f (%d of them)", k_name[q], c->pos.x, c->pos.z, to.x, to.z, p->peds->nzombie);
    return 1;
}

static void crew_out(Play *p, int q, const TrafficCar *c) {
    Vec3 s = v3_cross(c->fwd, v3(0, 1, 0));
    for (int m = 0; m < 2; m++) {
        Vec3 at = v3_add(c->pos, v3_scale(s, m ? 4.0f : -4.0f));
        at.y = play_ground_y(p->w, at);
        R[q].crew[m] = peds_spawn_bait(p->peds, at, atan2f(-c->fwd.z, c->fwd.x), q);
    }
    LOG("rescue: the %s is there, %d get out", k_name[q], (R[q].crew[0] >= 0) + (R[q].crew[1] >= 0));
}

/* the two of them: 1 while there is still somebody left */
static int crew(Play *p, int q, f32 dt) {
    Peds *ps = p->peds;
    int left = 0;
    for (int m = 0; m < 2; m++) {
        int i = R[q].crew[m];
        if (i < 0) continue;
        Ped *o = &ps->p[i];
        if (!o->active || !o->bait || o->hp <= 0 || o->state == PED_DEAD) {
            if (o->active && o->zombie) LOG("rescue: %s %d is one of them now", q ? "officer" : "ambulance man", i);
            R[q].crew[m] = -1;
            continue;
        }
        if (v3_dist_xz(o->a.pos, p->me) > GONE_R) { o->active = 0, R[q].crew[m] = -1; continue; }
        left++;
        o->flee_t = 0, o->foe = 0, o->hostile = 0, o->brawl_t = 0;
        int z = nearest(ps, o->a.pos, WALK_R + 30.0f, NULL);
        if (R[q].t > OUT_T) o->hp = 1;
        if (z < 0) { o->hunt = 0, o->goal = o->a.pos; continue; }
        const Actor *za = &ps->p[z].a;
        f32 d = v3_dist_xz(za->pos, o->a.pos);
        if (!q) { /* right up to it, the paddles out */
            o->goal = za->pos, o->has_goal = 1;
            o->a.aim = d < 6.0f ? 0.8f : 0.0f;
            continue;
        }
        if (d < 42.0f) R[q].shot += dt * 0.5f; /* (each of them counts) */
        if (R[q].shot < BULLETS_T) { o->hunt = (u8)(z + 1); continue; }
        o->hunt = 0, o->armed = 0, o->a.aim = 0; /* click, click: nothing left */
        o->goal = o->a.pos, o->goal_yaw = atan2f(-(za->pos.z - o->a.pos.z), za->pos.x - o->a.pos.x);
        if (d < 14.0f) {
            o->a.cheer = 1.0f; /* (the hands up) */
            if (!(R[q].screamed & (1 << m)) && p->sfx->nfear) {
                R[q].screamed |= 1 << m;
                f32 v = CLAMP(1.0f - v3_dist_xz(o->a.pos, p->me) / 70.0f, 0.0f, 1.0f);
                if (v > 0) snd_play(p->sfx->fear[(i + m) % p->sfx->nfear], 1.4f * v, 1.0f, play_pan_of(p, o->a.pos), 0);
            }
        }
    }
    return left;
}

static void siren(Play *p, int q, const TrafficCar *c) {
    if (c && R[q].st == R_DRIVE && p->sfx->siren) {
        f32 v = 0.45f * MAX(0.0f, 1.0f - v3_dist_xz(c->pos, p->me) / 220.0f), pitch = q ? 1.0f : 0.8f;
        if (R[q].ch < 0 || !snd_playing(R[q].ch)) R[q].ch = snd_play(p->sfx->siren, v, pitch, 0, 1);
        snd_set(R[q].ch, v, pitch, play_pan_of(p, c->pos));
    } else if (R[q].ch >= 0) snd_stop(R[q].ch), R[q].ch = -1;
}

void rescue_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    if (!p->traffic) return;
    for (int q = 0; q < 2; q++) {
        TrafficCar *c = car_of(p, q);
        R[q].t += dt, R[q].look -= dt;
        if (R[q].cool > 0) R[q].cool -= dt;
        if (ps->nzombie <= k_need[q] / 2) R[q].armed = 1;
        if (R[q].st != R_IDLE && (!c || !c->active || c->hp <= 0)) { /* blown up, or Redbeard took it: whoever is out goes on alone */
            if (R[q].st != R_OUT) { slot_back(q, c); siren(p, q, NULL); continue; }
            c = NULL;
        }
        switch (R[q].st) {
        case R_IDLE: {
            if (!R[q].armed || R[q].cool > 0 || ps->nzombie < k_need[q] || ps->zombie_hunt || R[q].look > 0 || p->me.y < -12.0f || p->me.y > 300.0f) break;
            R[q].look = 1.0f;
            int n = 0, z = nearest(ps, p->me, SEE_R, &n);
            if (z < 0 || n < SEEN) break;
            if (!send(p, q, ps->p[z].a.pos)) { R[q].look = 4.0f; break; }
            R[q].st = R_DRIVE, R[q].t = 0, R[q].armed = 0, R[q].screamed = 0, R[q].shot = 0, R[q].look = 2.0f;
            break;
        }
        case R_DRIVE: {
            int z = nearest(ps, c->pos, 400.0f, NULL);
            f32 d = z >= 0 ? v3_dist_xz(ps->p[z].a.pos, c->pos) : 1e9f;
            if (d < STOP_R || (c->arrived && d < WALK_R) || (R[q].t > DRIVE_T && d < 100.0f)) {
                traffic_goal_off(p->traffic, R[q].ti);
                crew_out(p, q, c);
                R[q].st = R_OUT, R[q].t = 0;
                break;
            }
            if (z < 0 || R[q].t > DRIVE_T) { /* nobody left to help / it cannot get there: on it drives, an ordinary car when he does not see it */
                traffic_goal_off(p->traffic, R[q].ti);
                LOG("rescue: the %s gives up", k_name[q]);
                R[q].st = R_LEFT, R[q].t = 0;
                break;
            }
            if (R[q].look <= 0) R[q].look = 2.0f, traffic_goto(p->traffic, p->w, R[q].ti, outbreak_by_road(p->w, ps->p[z].a.pos));
            break;
        }
        case R_OUT:
            if (c) c->eaten_t = EMPTY_T; /* (it stands, nobody in it) */
            if (crew(p, q, dt)) break;
            LOG("rescue: that was the %s's crew (%d zombies now)", k_name[q], ps->nzombie);
            if (!c) { slot_back(q, car_of(p, q)); break; }
            R[q].st = R_LEFT, R[q].t = 0;
            break;
        case R_LEFT: {
            Vec3 d = v3_sub(c->pos, p->me);
            f32 l = sqrtf(d.x * d.x + d.z * d.z);
            if (l > GONE_R || (R[q].t > EMPTY_T && l > 70.0f && d.x * p->cam_fwd.x + d.z * p->cam_fwd.z < 0.1f * l)) slot_back(q, c), c = NULL;
            else if (c->eaten_t > 0) c->eaten_t = EMPTY_T;
            break;
        }
        }
        siren(p, q, c);
    }
}

void rescue_glow(const Play *p) {
    for (int q = 0; q < 2; q++) {
        if ((R[q].st != R_DRIVE && R[q].st != R_OUT) || R[q].ti < 0) continue;
        const TrafficCar *c = &p->traffic->cars[R[q].ti];
        const CarVis *cv = carvis_get(c->model);
        if (!cv || !c->active || c->resc != q + 1) continue;
        Mat4 m = traffic_matrix(c), bm = carvis_body_xf(cv, &m);
        int k = fmodf((f32)p->now * 5.0f, 1.0f) < 0.5f;
        atmos_glow(m4_point(&bm, v3(-3.65f, q ? 3.9f : 5.6f, k ? 1.0f : -1.0f)), 2.4f, 1.0f);
    }
}
