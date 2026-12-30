/* The taxis - see taxi.h */
#include "taxi.h"
#include "carbuild.h"
#include "carvis.h"
#include "../audio/audio.h"
#include "../platform/platform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__3DS__) && !defined(BRW_N3DS)
#define NTAXI 2
#else
#define NTAXI TAXI_MAX
#endif
#define KERB 21.5f      /* from the middle of the road: he waits here */
#define FETCH_T 75.0f   /* it did not come: he gives up */
#define BOARD_T 14.0f
#define RIDE_T 150.0f
#define WALK_T 14.0f    /* to the shop's door, then he goes his own way */
#define TRIP_MIN 120.0f
#define TRIP_MAX 520.0f
#define SEAT_DROP 0.1f  /* (a sitting figure's position is its feet) */
#define SEEN 130.0f
#define REST_T 8.0f     /* between two fares */

enum { T_FREE, T_FETCH, T_BOARD, T_RIDE, T_WALK };
static struct {
    struct { int st, who, model; f32 t, rest; Vec3 at, to; } x[NTAXI]; /* who: ped index or -1, model: the car it was before */
    int vis, last; /* last: the ped who rode last (not the same one again at once) */
    f32 pick, look;
} T;

void taxi_init(void) {
    memset(&T, 0, sizeof T);
    T.vis = carbuild_make_taxi();
    for (int k = 0; k < NTAXI; k++) T.x[k].who = -1, T.x[k].rest = 2.0f + 5.0f * (f32)k;
    T.pick = 4.0f, T.last = -1;
}
int taxi_vis(void) { return T.vis; }

static int car_of(const Traffic *t, int k) { /* taxi k among the traffic cars, -1: none */
    for (int i = 0; i < t->n; i++) if (t->cars[i].taxi == k + 1) return i;
    return -1;
}
int taxi_riding(const Traffic *t) {
    for (int k = 0; k < NTAXI; k++) if (T.x[k].st == T_RIDE) return car_of(t, k);
    return -1;
}
static int fit(const TrafficCar *c) { return c->active && !c->driver && !c->shot && c->burn_t <= 0 && c->frozen_t <= 0 && c->eaten_t <= 0; }

/* an ordinary car far from him becomes taxi k */
static void make_taxi(const Play *p, int k) {
    Traffic *t = p->traffic;
    for (int i = 0; i < t->n; i++) {
        TrafficCar *c = &t->cars[i];
        if (!fit(c) || !c->on_lane || c->patrol || c->amb || c->gov || c->tank || c->resc || c->taxi || c->goal_on) continue;
        if (c->road == p->w->ip_lroad || c->model == t->cr_model || v3_dist_xz(c->pos, p->me) < 170.0f) continue;
        T.x[k].model = c->model;
        c->taxi = (u8)(k + 1), c->model = T.vis, c->hp = 3;
        if (TESTENV("BRW_TAXI")) LOG("taxi %d: traffic car %d", k, i);
        return;
    }
}

/* he is on his own feet again: at `at` (NULL: where he stands), walking on along the pavement */
static void let_go(Peds *ps, const World *w, int k, const Vec3 *at) {
    int i = T.x[k].who;
    T.x[k].who = -1;
    if (i < 0) return;
    Ped *pd = &ps->p[i];
    if (!pd->active || (pd->tq != TQ_TAXI && !pd->seated)) return; /* (his slot is somebody else's now) */
    if (pd->seated) {
        pd->seated = 0, pd->a.sit = 0;
        if (at) pd->a.pos = *at;
        pd->a.on_ground = 0;
    }
    pd->a.wave = 0, pd->tq = 0;
    peds_rejoin_walk(ps, w, i);
}
static void done(Peds *ps, Traffic *t, const World *w, int k, const Vec3 *at) {
    let_go(ps, w, k, at);
    int ti = car_of(t, k);
    if (ti >= 0) traffic_goal_off(t, ti);
    T.x[k].st = T_FREE, T.x[k].rest = REST_T;
}

void taxi_hijacked(Peds *ps, Traffic *t, const World *w, int ti, Vec3 out) {
    int k = t->cars[ti].taxi - 1;
    if (k < 0 || k >= NTAXI) return;
    int who = T.x[k].st == T_RIDE ? T.x[k].who : -1;
    done(ps, t, w, k, &out);
    if (who >= 0) ps->p[who].flee_t = 7.0f;
    t->cars[ti].taxi = 0, t->cars[ti].model = T.x[k].model; /* (the slot comes back later as an ordinary car) */
    T.x[k].rest = 45.0f;
    LOG("taxi %d: hijacked, passenger %d on foot (seated %d)", k, who, who >= 0 ? ps->p[who].seated : 0);
}

/* the point on the pavement beside the road nearest q; 0: no road near */
static int kerb_at(const World *w, Vec3 q, Vec3 *out) {
    int b = -1;
    f32 bd = 32.0f * 32.0f;
    for (int g = 0; g < w->nlane; g++) {
        f32 d = v3_dist2_xz(w->lane[g], q);
        if (d < bd && fabsf(w->lane[g].y - q.y) < 4.0f) bd = d, b = g;
    }
    if (b < 0 || bd < 1.0f) return 0;
    if (w->ip_lroad >= 0 && b >= w->lroad[w->ip_lroad].first && b < w->lroad[w->ip_lroad].first + w->lroad[w->ip_lroad].n) return 0;
    f32 d = sqrtf(bd), s = MIN(d, KERB) / d;
    *out = v3(w->lane[b].x + (q.x - w->lane[b].x) * s, q.y, w->lane[b].z + (q.z - w->lane[b].z) * s);
    return 1;
}

/* somebody near Redbeard wants a taxi, and one is free: off it goes to fetch him */
static void new_fare(Play *p) {
    Peds *ps = p->peds;
    Traffic *t = p->traffic;
    const World *w = p->w;
    int best = -1, k = -1, ti = -1;
    f32 bd = 1e9f;
    Vec3 at = {0}, q;
    for (int i = 0; i < MAX_STREET; i++) {
        const Ped *pd = &ps->p[i];
        if (i == T.last || !peds_calm_walker(ps, i) || pd->tq || pd->talk || pd->buy || pd->hothead || pd->sick_t > 0 || pd->a.dance || world_on_beach(w, pd->wi)) continue;
        f32 d = v3_dist_xz(pd->a.pos, p->me);
        if (d < 22.0f || d > 110.0f) continue;
        d = fabsf(d - 45.0f); /* (where he can see it) */
        if (d < bd && kerb_at(w, pd->a.pos, &q)) bd = d, best = i, at = q;
    }
    if (best < 0) return;
    bd = 1e9f;
    for (int j = 0; j < NTAXI; j++) {
        int c = car_of(t, j);
        if (c < 0 || T.x[j].st != T_FREE || T.x[j].rest > 0 || (t->cars[c].active && !fit(&t->cars[c]))) continue;
        f32 d = t->cars[c].active ? v3_dist_xz(t->cars[c].pos, at) : 1e8f;
        if (d < bd) bd = d, k = j, ti = c;
    }
    if (k < 0) return;
    if (bd > 300.0f && !traffic_place_near(t, w, ti, at, 110.0f, 240.0f, p->cam_fwd)) return; /* (far off: from round the corner) */
    if (!traffic_goto(t, w, ti, at)) { traffic_goal_off(t, ti); return; }
    T.x[k].st = T_FETCH, T.x[k].who = T.last = best, T.x[k].at = at, T.x[k].t = 0;
    ps->p[best].tq = TQ_TAXI, ps->p[best].goal = at;
    if (TESTENV("BRW_TAXI")) LOG("taxi %d: ped %d waves at %.0f %.0f, the car is %.0f away (f%d)", k, best, at.x, at.z, v3_dist_xz(t->cars[ti].pos, at), p->frame);
}

/* a shop somewhere else on the island, with a road to it - near Redbeard if there is one: he sees them get out, and people far
 * from him are cleared away */
static int set_off(Play *p, int k, int ti) {
    const World *w = p->w;
    for (int n = 0; n < 60 && w->ncustom; n++) {
        const Vec3 to = w->custom[(int)play_rnd(0, (f32)w->ncustom - 0.01f)].front;
        f32 d = v3_dist_xz(to, T.x[k].at);
        if (d < TRIP_MIN || d > TRIP_MAX || (n < 40 && v3_dist_xz(to, p->me) > SEEN) || !traffic_goto(p->traffic, w, ti, to)) continue;
        if (v3_dist_xz(p->traffic->goal[TAXI_GOAL(k + 1)], to) > 45.0f) continue;
        T.x[k].to = to;
        return 1;
    }
    return 0;
}

static Vec3 door_of(const TrafficCar *c, Vec3 q) { /* beside the back seat, on the side q is */
    Vec3 s = v3_cross(c->fwd, v3(0, 1, 0));
    f32 k = v3_dot(s, v3_sub(q, c->pos)) >= 0 ? 4.6f : -4.6f;
    return v3_add(c->pos, v3_add(v3_scale(s, k), v3_scale(c->fwd, -1.5f)));
}
static void horn(const Play *p, const TrafficCar *c) {
    f32 v = 0.45f * (1.0f - v3_dist_xz(c->pos, p->me) / 110.0f);
    if (v > 0 && p->sfx->horn[2]) snd_play(p->sfx->horn[2], v, 1.15f, play_pan_of(p, c->pos), 0);
}

void taxi_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    Traffic *t = p->traffic;
    if (T.vis < 0 || !t || TESTENV("BRW_NOTAXI")) return;
    int look = (T.look -= dt) <= 0;
    if (look) T.look = 1.5f;
    for (int k = 0; k < NTAXI; k++) {
        if (T.x[k].rest > 0) T.x[k].rest -= dt;
        int ti = car_of(t, k);
        if (ti < 0) {
            if (T.x[k].st != T_FREE) done(ps, t, p->w, k, NULL);
            if (look && T.x[k].rest <= 0) make_taxi(p, k);
            continue;
        }
        if (T.x[k].st == T_FREE) continue;
        TrafficCar *c = &t->cars[ti];
        int i = T.x[k].who;
        Ped *pd = i >= 0 ? &ps->p[i] : NULL;
        Vec3 door = door_of(c, T.x[k].st == T_RIDE ? T.x[k].to : pd ? pd->a.pos : T.x[k].at);
        T.x[k].t += dt;
        int in_it = T.x[k].st == T_RIDE;
        if (!pd || !pd->active || pd->state != PED_WALK || pd->hp <= 0 || (in_it ? !pd->seated || pd->medic : pd->tq != TQ_TAXI)) { /* frightened, shot, gone */
            if (TESTENV("BRW_TAXI")) LOG("taxi %d: lost ped %d in state %d (car %.0f away, active %d ped state %d hp %d flee %.0f foe %d)", k, i, T.x[k].st, v3_dist_xz(c->pos, p->me),
                                         pd ? pd->active : -1, pd ? pd->state : -1, pd ? pd->hp : -1, pd ? pd->flee_t : 0, pd ? pd->foe : 0);
            done(ps, t, p->w, k, &door);
            continue;
        }
        if (T.x[k].st != T_WALK && !fit(c)) { /* the car is wrecked, burning, frozen */
            if (TESTENV("BRW_TAXI")) LOG("taxi %d: wrecked", k);
            done(ps, t, p->w, k, &door);
            pd->flee_t = 6.0f;
            continue;
        }
        switch (T.x[k].st) {
        case T_FETCH: {
            pd->goal = T.x[k].at;
            pd->goal_yaw = atan2f(-(c->pos.z - pd->a.pos.z), c->pos.x - pd->a.pos.x);
            f32 d = v3_dist_xz(c->pos, pd->a.pos);
            pd->a.wave = v3_dist2_xz(pd->a.pos, T.x[k].at) < 9.0f && (d < 70.0f || fmodf(T.x[k].t, 5.0f) < 3.0f) ? 1.0f : 0.0f;
            if (c->arrived) horn(p, c), T.x[k].st = T_BOARD, T.x[k].t = 0;
            else if (T.x[k].t > FETCH_T) done(ps, t, p->w, k, NULL);
            break;
        }
        case T_BOARD:
            pd->a.wave = 0;
            pd->goal = door;
            if (v3_dist_xz(pd->a.pos, door) < 1.6f) {
                pd->tq = 0, pd->seated = 1;
                if (set_off(p, k, ti)) {
                    T.x[k].st = T_RIDE, T.x[k].t = 0;
                    if (TESTENV("BRW_TAXI")) LOG("taxi %d: ped %d got in, off to %.0f %.0f (f%d)", k, i, T.x[k].to.x, T.x[k].to.z, p->frame);
                } else done(ps, t, p->w, k, &door);
            } else if (T.x[k].t > BOARD_T) done(ps, t, p->w, k, NULL);
            break;
        case T_RIDE:
            if (!c->arrived && T.x[k].t < RIDE_T) break;
            if (TESTENV("BRW_TAXI")) LOG("taxi %d: ped %d put off at %.0f %.0f after %.0f s", k, i, c->pos.x, c->pos.z, T.x[k].t);
            pd->seated = 0, pd->a.sit = 0, pd->a.pos = door, pd->a.on_ground = 0;
            pd->tq = TQ_TAXI, pd->goal = T.x[k].to, pd->goal_yaw = atan2f(-(c->pos.z - T.x[k].to.z), c->pos.x - T.x[k].to.x);
            T.x[k].st = T_WALK, T.x[k].t = 0;
            if (p->sfx->coin) {
                f32 v = 0.6f * (1.0f - v3_dist_xz(c->pos, p->me) / 60.0f);
                if (v > 0) snd_play(p->sfx->coin, v, 1.0f, play_pan_of(p, c->pos), 0);
            }
            break;
        case T_WALK: /* to the shop; the taxi drives on once he is clear of it */
            if (c->goal_on && T.x[k].t > 2.0f) traffic_goal_off(t, ti);
            if (v3_dist_xz(pd->a.pos, T.x[k].to) < 1.5f || T.x[k].t > WALK_T) done(ps, t, p->w, k, NULL);
            break;
        }
    }
    if ((T.pick -= dt) <= 0) {
        T.pick = TESTENV("BRW_TAXI") ? 1.0f : play_rnd(5.0f, 14.0f);
        new_fare(p);
    }
}

int taxi_cam(const Play *p, Vec3 *eye, Vec3 *at) { /* (test: the camera on the first one waving / riding) */
    for (int k = 0; k < NTAXI; k++) {
        int ti = car_of(p->traffic, k);
        if (ti < 0 || T.x[k].who < 0 || T.x[k].st != atoi(TESTENV("BRW_TAXICAM"))) continue;
        const TrafficCar *c = &p->traffic->cars[ti];
        Vec3 s = v3_cross(c->fwd, v3(0, 1, 0));
        const Ped *pd = &p->peds->p[T.x[k].who];
        int ride = T.x[k].st == T_RIDE;
        *at = v3_add(ride ? c->pos : pd->a.pos, v3(0, 3, 0));
        *eye = v3_add(*at, ride ? v3_add(v3_scale(s, 13.0f), v3_add(v3_scale(c->fwd, 5.0f), v3(0, 5, 0))) : v3(cosf(pd->a.yaw) * 11.0f, 3.0f, -sinf(pd->a.yaw) * 11.0f));
        return 1;
    }
    return 0;
}

void taxi_late(Play *p) {
    const CarVis *cv = carvis_get(T.vis);
    for (int k = 0; cv && k < NTAXI; k++) {
        int ti = car_of(p->traffic, k);
        if (ti < 0 || T.x[k].st != T_RIDE || T.x[k].who < 0) continue;
        const TrafficCar *c = &p->traffic->cars[ti];
        Ped *pd = &p->peds->p[T.x[k].who];
        if (!pd->active || !pd->seated) continue;
        Mat4 m = traffic_matrix(c);
        pd->a.pos = v3_add(carvis_seat(cv, &m), v3(-2.9f * m.m[0], -2.9f * m.m[1] - SEAT_DROP, -2.9f * m.m[2])); /* the back seat */
        pd->a.sit = 2; /* (the legs straight out, not down through the floor) */
        pd->a.yaw = atan2f(-m.m[2], m.m[0]);
    }
}
