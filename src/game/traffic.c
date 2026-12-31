#include "traffic.h"
#include "ambulance.h"
#include "police.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../render/render.h"
#include "carvis.h"
#include "../platform/platform.h"


#define LANE_SPEED 26.0f
#define CAR_R 4.5f
#define SHOVE_SIDE (c->shove_s > 0 ? 8.0f : 11.0f) /* pushed aside: out on the pavement / over in the other lane */
#define GOV_CAR_K 1.2f
/* 16-12 (8 cars in a queue down in the desert town while the road at Redbeard was empty): a car that has moved less
 * than STUCK_MOVE in STUCK_TIME s, more than STUCK_FAR from him and out of his view, comes back on a road near him */
#define STUCK_MOVE 20.0f
#define STUCK_TIME 20.0f
#define STUCK_FAR 110.0f

static u32 g_rng = 1;
static u32 rnd(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}




/* the fort's patrol: a square of half size A with corners rounded with radius R, at distance s along it */
static void rrect_pose(f32 A, f32 R, f32 s, Vec3 *p, Vec3 *f) {
    f32 L = A - R, side = 2.0f * L, arc = 1.5707963f * R, per = 4.0f * (side + arc);
    s = fmodf(s, per);
    if (s < 0) s += per;
    int q = (int)(s / (side + arc));
    f32 u = s - q * (side + arc);
    f32 x, z, fx, fz;
    if (u < side) { x = A; z = -L + u; fx = 0; fz = 1; } /* along +z on the +x side */
    else { f32 a = (u - side) / R; x = L + R * cosf(a); z = L + R * sinf(a); fx = -sinf(a); fz = cosf(a); }
    for (int k = 0; k < q; k++) { f32 t = x; x = -z; z = t; t = fx; fx = -fz; fz = t; } /* quarter turns */
    *p = v3(x, 0, z);
    *f = v3(fx, 0, fz);
}



/* lane traffic: position + heading on the loop at sample position ls (dir = travel direction) */
static void lane_pose(const World *w, TrafficCar *c) {
    if (c->road < 0 || c->road >= w->nlroad) c->road = 0;
    const __typeof__(w->lroad[0]) *r = &w->lroad[c->road];
    int n = r->n, i, j;
    if (r->loop) i = ((int)floorf(c->ls) % n + n) % n, j = (i + 1) % n;
    else { /* an open road: stay on it */
        c->ls = CLAMP(c->ls, 0.0f, (f32)n - 1.001f);
        i = (int)floorf(c->ls), j = i + 1;
    }
    f32 t = c->ls - floorf(c->ls);
    Vec3 a = w->lane[r->first + i], b = w->lane[r->first + j];
    Vec3 p = v3_add(a, v3_scale(v3_sub(b, a), t));
    Vec3 d = v3_norm(v3(b.x - a.x, 0, b.z - a.z));
    if (c->dir < 0) d = v3_scale(d, -1.0f);
    Vec3 right = v3(-d.z, 0, d.x); /* right-hand traffic */
    c->pos = v3_add(p, v3_scale(right, c->road == w->ip_lroad ? 5.6f + c->pull * 7.0f : 6.5f + c->pull * 10.0f + c->side + c->shove)); /* middle of the right lane (island roads: 2 x 13, the Ice Planet's 2 x 11);
                                                                                                    * pulled over: out on the pavement (18-12) */
    c->pos.y = p.y;
    GroundHit g; /* round 40 (world check): on the ground itself - at junctions the road's sample height and the ground part
                  * (the side road glides into the main road's height), cars floated up to 1.2 there */
    if (world_ground(w, c->pos.x, c->pos.z, p.y + 2.5f, &g) && fabsf(g.y - p.y) < 2.0f) c->pos.y = g.y;
    c->fwd = d;
}

/* a road traffic uses: not a short dead end (the paint shop's spur, the space base's drive: a car would just turn round) */
static int road_open(const World *w, int r) {
    const __typeof__(w->lroad[0]) *rd = &w->lroad[r];
    return rd->loop || rd->n >= 20 || (rd->end_road[0] >= 0 && rd->end_road[1] >= 0);
}

/* put a car at global lane sample g (any road) */
static void lane_place(const World *w, TrafficCar *c, int g) {
    g = ((g % w->nlane) + w->nlane) % w->nlane;
    c->road = 0;
    for (int r = 0; r < w->nlroad; r++)
        if (g >= w->lroad[r].first && g < w->lroad[r].first + w->lroad[r].n) c->road = r;
    c->ls = (f32)(g - w->lroad[c->road].first);
    if (!road_open(w, c->road) || c->road == w->ip_lroad) c->road = 0, c->ls = (f32)(g % w->lroad[0].n); /* (the Ice Planet: its own cars only) */
    c->bl_t = 0;
}

/* 19-12: the ambulance finds its way. The roads as a graph (ends joined by end_road, T-junctions by tj), a search from the goal's
 * road gives each road its number of roads to go (rdist); at a junction or a road end the car takes the road that is nearer. */
static void blend_start(TrafficCar *c, f32 dur);
static void route_roads(Traffic *t, const World *w, int sl) {
    int n = MIN(w->nlroad, 16), q[16], qh = 0, qt = 0;
    u8 *rdist = t->rdist[sl];
    memset(rdist, 255, sizeof t->rdist[sl]);
    if (t->groad[sl] < 0 || t->groad[sl] >= n) return;
    rdist[t->groad[sl]] = 0, q[qt++] = t->groad[sl];
    while (qh < qt) {
        int u = q[qh++], nb[40], nn = 0;
        for (int e = 0; e < 2; e++) if (w->lroad[u].end_road[e] >= 0) nb[nn++] = w->lroad[u].end_road[e];
        for (int j = 0; j < w->ntj && nn < 38; j++) {
            if (w->tj[j].main == u) nb[nn++] = w->tj[j].side;
            if (w->tj[j].side == u) nb[nn++] = w->tj[j].main;
        }
        for (int k = 0; k < nn; k++) {
            int v = nb[k];
            if (v < 0 || v >= n || v == w->ip_lroad || rdist[v] != 255) continue;
            rdist[v] = (u8)(rdist[u] + 1), q[qt++] = v;
        }
    }
}
/* along road r from ls to sample s: samples to go in direction dir (+: ahead) */
static f32 along(const World *w, int r, f32 ls, f32 s, int dir) {
    f32 d = (s - ls) * (f32)dir;
    if (w->lroad[r].loop) {
        f32 n = (f32)w->lroad[r].n;
        while (d < 0) d += n;
        while (d >= n) d -= n;
    }
    return d;
}
/* the way to drive on the car's road: towards the goal on the goal's road, else towards the exit to the nearest road */
static int goal_dir(const Traffic *t, const World *w, const TrafficCar *c) {
    int r = c->road, n = w->lroad[r].n, sl = MAX(0, c->goal_on - 1);
    const u8 *rdist = t->rdist[sl];
    f32 s = -1;
    if (r == t->groad[sl]) s = t->gs[sl];
    else {
        int best = rdist[r];
        for (int e = 0; e < 2; e++) {
            int nr = w->lroad[r].end_road[e];
            if (nr >= 0 && nr < 16 && rdist[nr] < best) best = rdist[nr], s = e ? (f32)n - 1.0f : 0.0f;
        }
        for (int j = 0; j < w->ntj; j++)
            if (w->tj[j].main == r && w->tj[j].side >= 0 && w->tj[j].side < 16 && rdist[w->tj[j].side] < best)
                best = rdist[w->tj[j].side], s = (f32)w->tj[j].s;
    }
    if (s < 0) return c->dir;
    if (w->lroad[r].loop) return along(w, r, c->ls, s, 1) <= (f32)n * 0.5f ? 1 : -1;
    return s >= c->ls ? 1 : -1;
}

int traffic_goto(Traffic *t, const World *w, int i, Vec3 goal) {
    if (i < 0 || i >= t->n || !w->nlane) return 0;
    int bg = -1;
    f32 bd = 65.0f * 65.0f; /* (the ambulance men walk up to 70 - AMB_REACH) */
    for (int g = 0; g < w->nlane; g++) {
        Vec3 d = v3_sub(w->lane[g], goal);
        f32 dd = d.x * d.x + d.z * d.z;
        if (dd < bd && fabsf(d.y) < 12.0f) {
            int r = 0;
            for (int k = 0; k < w->nlroad; k++) if (g >= w->lroad[k].first && g < w->lroad[k].first + w->lroad[k].n) r = k;
            if (r == w->ip_lroad) continue;
            bd = dd, bg = g;
        }
    }
    if (bg < 0) { if (TESTENV("BRW_LOGAMB")) LOG("traffic %d: no road within 65 of %.0f %.1f %.0f", i, goal.x, goal.y, goal.z); return 0; }
    TrafficCar *c = &t->cars[i];
    int sl = c->tank == 4 || c->resc == 3 ? KFOE_GOAL : c->taxi ? TAXI_GOAL(c->taxi) : c->resc ? c->resc + 5 : c->tank > 1 ? c->tank + 2 : c->tank ? 2 : c->gov == 2 ? 3 : c->gov ? 1 : 0;
    for (int k = 0; k < w->nlroad; k++)
        if (bg >= w->lroad[k].first && bg < w->lroad[k].first + w->lroad[k].n) t->groad[sl] = k, t->gs[sl] = (f32)(bg - w->lroad[k].first);
    t->goal[sl] = w->lane[bg];
    route_roads(t, w, sl);
    c->goal_on = sl + 1, c->arrived = 0, c->tries = 0;
    if (TESTENV("BRW_LOGAMB")) {
        char rs[80] = "";
        for (int k = 0; k < w->nlroad && k < 16; k++) snprintf(rs + strlen(rs), sizeof rs - strlen(rs), "%d ", t->rdist[sl][k] == 255 ? -1 : t->rdist[sl][k]);
        LOG("traffic %d: goal road %d (car on road %d), roads to go: %s", i, t->groad[sl], c->road, rs);
    }
    if (t->rdist[sl][c->road] == 255) { c->goal_on = 0; return 0; } /* (no way there by road) */
    int d = goal_dir(t, w, c);
    if (d != c->dir) { /* turn round where it is */
        blend_start(c, 1.6f);
        c->dir = d;
        c->speed *= 0.3f;
    }
    if (TESTENV("BRW_LOGAMB")) LOG("traffic %d: going to road %d sample %.0f (%.0f %.0f), %d roads away", i, t->groad[sl], t->gs[sl], t->goal[sl].x, t->goal[sl].z, t->rdist[sl][c->road]);
    return 1;
}
void traffic_goal_off(Traffic *t, int i) {
    if (i >= 0 && i < t->n) t->cars[i].goal_on = t->cars[i].arrived = 0;
}

/* start a soft change: the car glides from where it is now onto its (new) lane pose */
static void blend_start(TrafficCar *c, f32 dur) {
    c->bl_pos = c->pos;
    c->bl_yaw = atan2f(c->fwd.x, c->fwd.z);
    c->bl_t = c->bl_dur = dur;
}

static Vec3 g_avoid; /* the player: keep spawns well away from here */
#define SPAWN_CLEAR 90.0f

static void spawn_lane_cars(Traffic *t, const World *w, int count, int exclude) {
    int nm = carvis_count(), ip = carvis_find("ip"), ok = 0;
    for (int m = 0; m < nm; m++) ok += m != exclude && m != ip;
    if (!w->nlane || !ok) return; /* (round 68: no car it may use - the pick below would loop for ever) */
    for (int i = 0; i < count && t->n < MAX_TRAFFIC; i++) {
        TrafficCar *c = &t->cars[t->n];
        memset(c, 0, sizeof *c);
        c->on_lane = 1;
        c->dir = (i & 1) ? 1 : -1;
        lane_place(w, c, (i * w->nlane) / count + (int)(rnd() % 7));
        c->cruise = LANE_SPEED * (0.8f + 0.4f * (f32)(rnd() & 255) / 255.0f);
        c->speed = c->cruise;
        do c->model = (int)(rnd() % nm);
        while (c->model == exclude || c->model == ip); /* (the Ice Planet buggy only drives up there) */
        while (c->model == exclude || c->model == ip || c->model == carvis_find("gb") || c->model == carvis_find("rk")) c->model = (c->model + 1) % nm; /* (Governor Broadside's own car, the king's: only theirs) */
        c->active = 1;
        c->burn_t = 0;
        c->hp = 2; /* two crashes (or shots) before it breaks (1 in round 30-32, 3 until round 41: -20 % rounded) */
        lane_pose(w, c);
        Vec3 dd = v3_sub(c->pos, g_avoid);
        if (v3_dot(dd, dd) < SPAWN_CLEAR * SPAWN_CLEAR) continue; /* too close to the player */
        t->n++;
    }
}

/* round 55: the Ice Planet's ring road - full of Ice Planet cars (Commander Cold's racer "cc" and the ice buggy "ip"), and nothing
 * else; they stay up there (recycled only on that road) */
#define ICE_CARS 7 /* (round 58e: 12 -> 7, 40 % fewer) */
static void ice_car_reset(TrafficCar *c) {
    c->active = 1;
    c->hp = 2;
    c->stun = c->waited = c->ghost = c->rev_t = 0;
    c->frozen_t = c->burn_t = c->skid_t = 0;
    c->boff = c->bvel = v3(0, 0, 0);
    c->pull = 0;
    c->dents = c->hit_t = 0;
    c->byaw = c->bspin = 0;
    c->honked = c->angry = 0;
    c->hero_hit = 0;
    c->speed = c->cruise;
    c->bl_t = 0;
}
static void spawn_ice_cars(Traffic *t, const World *w) {
    int r = w->ip_lroad, m0 = carvis_find("cc"), m1 = carvis_find("ip");
    if (r < 0 || r >= w->nlroad || m0 < 0) return;
    int n = w->lroad[r].n;
    for (int i = 0; i < ICE_CARS && t->n < MAX_TRAFFIC; i++) {
        TrafficCar *c = &t->cars[t->n++];
        memset(c, 0, sizeof *c);
        c->on_lane = 1;
        c->road = r;
        c->dir = (i & 1) ? 1 : -1;
        c->ls = (f32)((i * n) / ICE_CARS + (int)(rnd() % 5));
        c->cruise = LANE_SPEED; /* (round 55h: all the same speed - on the ring the fast ones caught up with the slow and they drove
                                 * in queues of 5 with empty road between) */
        c->model = (i % 2 == 0 || m1 < 0) ? m0 : m1;
        ice_car_reset(c);
        lane_pose(w, c);
    }
}

void traffic_spawn(Traffic *t, const World *w, int count, u32 seed, int exclude, Vec3 avoid) {
    t->n = 0;
    t->cr_model = exclude;
    t->pirate_drv = carvis_find("bj");
    g_avoid = avoid;
    g_rng = seed | 1;
    (void)count; /* (the island: 14 cars on the ring road) */
    spawn_lane_cars(t, w, 14, exclude);
    spawn_ice_cars(t, w);
}


#define DECK_H 6.0f /* further up / down than this: on another level (a ramp or bridge over the road, a car park's floor) */
/* our own road's height `ahead` units further on */
static f32 road_y_ahead(const World *w, const TrafficCar *c, f32 ahead) {
    if (!c->on_lane || c->road < 0 || c->road >= w->nlroad) return c->pos.y;
    const __typeof__(w->lroad[0]) *r = &w->lroad[c->road];
    int i = (int)floorf(c->ls + c->dir * ahead / 4.0f); /* (a sample every 4) */
    i = r->loop ? (i % r->n + r->n) % r->n : CLAMP(i, 0, r->n - 1);
    return w->lane[r->first + i].y;
}
/* slow down for something at q: only what is in front, inside our lane corridor */
static f32 limit_for(const World *w, const TrafficCar *c, Vec3 fwd, Vec3 q, f32 target) {
    Vec3 d = v3_sub(q, c->pos);
    if (fabsf(d.y) > 12.0f) return target; /* (round 55: the Ice Planet hangs over the island - not in the way down there; 17-12: 25 -> 12, the
                                           * car park's floors are 22 apart - a car on the floor above stopped the one below) */
    f32 ahead = v3_dot(d, fwd), side = fabsf(d.x * fwd.z - d.z * fwd.x);
    /* stops 14 behind (centre to centre: a gap of ~5 between the bumpers, also standing in a queue) */
    if (ahead > 0.5f && ahead < 32.0f && side < 5.5f && (!c->on_lane || fabsf(d.y) < 3.0f || fabsf(q.y - road_y_ahead(w, c, ahead)) < DECK_H))
        target = MIN(target, c->cruise * CLAMP((ahead - 14.0f) / 18.0f, 0.0f, 1.0f));
    return target;
}

/* turn round into the other lane (queue or blocked road: find another way). 0 if the other lane is taken. */
static int turned(const Traffic *t, const World *w, int i, TrafficCar *out) { /* car i in the other lane */
    TrafficCar n = t->cars[i];
    n.boff = n.bvel = v3(0, 0, 0);
    n.pull = 0;
    n.side = n.side_to = n.side_t = 0, n.tries = 0;
    n.dents = n.hit_t = 0;
    n.byaw = n.bspin = 0;
    n.skid_t = 0;
    if (!n.on_lane) return 0;
    n.dir = -n.dir;
    lane_pose(w, &n);
    n.speed = 0;
    n.waited = n.rev_t = n.ghost = 0;
    *out = n;
    for (int k = 0; k < t->n; k++) {
        const TrafficCar *o = &t->cars[k];
        Vec3 d = v3_sub(o->pos, n.pos);
        if (k != i && o->active && fabsf(d.y) < DECK_H && d.x * d.x + d.z * d.z < (2 * CAR_R + 3) * (2 * CAR_R + 3)) return 0;
    }
    return 1;
}
int traffic_uturn(Traffic *t, const World *w, int i) {
    TrafficCar *c = &t->cars[i], n;
    if (c->held || !turned(t, w, i, &n)) return 0;
    n.pos = c->pos, n.fwd = c->fwd; /* round 37: turns round in a soft U (not a jump to the other lane) */
    blend_start(&n, 2.2f);
    *c = n;
    return 1;
}
int traffic_other_side(const Traffic *t, const World *w, int i, Vec3 *pos, Vec3 *fwd) {
    TrafficCar n = t->cars[i];
    int ok = turned(t, w, i, &n);
    *pos = n.pos, *fwd = n.fwd;
    return ok;
}
int traffic_put_down(Traffic *t, const World *w, int i) {
    TrafficCar n;
    if (!turned(t, w, i, &n)) return 0;
    n.held = 0, n.bl_t = 0, n.shove = n.shove_t = 0, n.stun = 1.2f;
    t->cars[i] = n;
    return 1;
}
void traffic_let_go(Traffic *t, const World *w, int i) {
    TrafficCar *c = &t->cars[i];
    if (!c->held) return;
    c->held = 0;
    TrafficCar n = *c;
    lane_pose(w, &n);
    c->boff = v3(0, MAX(0.0f, c->pos.y - n.pos.y), 0), c->bvel = v3(0, 0, 0); /* (falls: settle) */
    c->pos.y = n.pos.y, c->speed = 0, c->stun = 1.5f;
    blend_start(c, 1.5f);
}
void traffic_make_way(Traffic *t, Vec3 p, f32 lo, f32 hi) {
    for (int k = 0; k < t->n; k++) {
        TrafficCar *c = &t->cars[k];
        if (!c->active || c->held || c->tank) continue;
        Vec3 d = v3_sub(p, c->pos);
        f32 l = sqrtf(d.x * d.x + d.z * d.z);
        if (l > lo && l < hi && fabsf(d.y) < DECK_H && d.x * c->fwd.x + d.z * c->fwd.z > 0.6f * l) c->stun = MAX(c->stun, 0.4f);
    }
}

/* the gang patrols (round the fort / the islander camp): a closed route given by c->pang (an angle on a circle, or
 * the distance along the fort's rounded square), driven in c->dir; otherwise they act like lane traffic (round 44) */
static f32 patrol_scale(const World *w, const TrafficCar *c) {
    int k = c->patrol - 1;
    return w->patrol_sq[k] != 0 ? 1.0f : 1.0f / w->patrol_r[k]; /* (pang per unit driven) */
}
static void patrol_pose(const World *w, TrafficCar *c) {
    int k = c->patrol - 1;
    f32 r = w->patrol_r[k];
    Vec3 p, pf;
    if (w->patrol_sq[k] < 0) { /* round 65: the king's car - forward along a line, then back in reverse (always facing +x) */
        f32 L = -w->patrol_sq[k];
        c->pang = CLAMP(c->pang, -L, L);
        p = v3_add(w->patrol_c[k], v3(c->pang, 0, 0));
        pf = v3(1, 0, 0);
        GroundHit g;
        p.y = world_ground(w, p.x, p.z, w->patrol_c[k].y + 20.0f, &g) ? g.y : w->patrol_c[k].y;
        c->pos = p;
        c->fwd = pf;
        return;
    }
    if (w->patrol_sq[k] > 0) { /* round the fort, clear of the corner towers */
        rrect_pose(w->patrol_sq[k], r, c->pang, &p, &pf);
        p = v3_add(w->patrol_c[k], p);
    } else {
        p = v3_add(w->patrol_c[k], v3(cosf(c->pang) * r, 0, sinf(c->pang) * r));
        pf = v3(-sinf(c->pang), 0, cosf(c->pang));
    }
    if (c->dir < 0) pf = v3_scale(pf, -1.0f);
    GroundHit g;
    p.y = world_ground(w, p.x, p.z, w->patrol_c[k].y + 60.0f, &g) ? g.y : w->patrol_c[k].y;
    c->pos = p;
    c->fwd = pf;
}
/* move back along its own route by d units (lane or patrol); 0 if it has none */
static int route_back(const World *w, TrafficCar *c, f32 d) {
    if (c->on_lane) {
        c->ls -= c->dir * d / 4.0f;
        lane_pose(w, c);
        return 1;
    }
    if (c->patrol) {
        c->pang -= c->dir * d * patrol_scale(w, c);
        patrol_pose(w, c);
        return 1;
    }
    return 0;
}

/* knocked about after a crash: settles back onto the road */
static void settle(TrafficCar *c, f32 dt) {
    c->bvel.y -= 40.0f * dt;
    c->boff = v3_add(c->boff, v3_scale(c->bvel, dt));
    if (c->boff.y < 0) { c->boff.y = 0; c->bvel.y = 0; }
    f32 fr = expf(-5.0f * dt), back = expf(-1.6f * dt);
    c->bvel.x *= fr; c->bvel.z *= fr;
    c->boff.x *= back; c->boff.z *= back;
    c->byaw += c->bspin * dt;
    c->bspin *= expf(-3.0f * dt);
    if (c->skid_t <= 0) c->byaw *= back;
}

/* glide from where it was onto its route (a turn, not a jump) */
static void blend_step(const World *w, TrafficCar *c, f32 dt) {
    if (c->bl_t <= 0) return;
    c->bl_t -= dt;
    f32 k = CLAMP(1.0f - c->bl_t / c->bl_dur, 0.0f, 1.0f);
    k = k * k * (3.0f - 2.0f * k);
    f32 a1 = atan2f(c->fwd.x, c->fwd.z), da = a1 - c->bl_yaw;
    while (da > 3.14159265f) da -= 6.2831853f;
    while (da < -3.14159265f) da += 6.2831853f;
    if (fabsf(da) > 2.8f) da = fabsf(da); /* a U-turn: always round to the left (right-hand traffic) */
    f32 a = c->bl_yaw + da * k;
    c->fwd = v3(sinf(a), 0, cosf(a));
    f32 y = c->pos.y;
    c->pos = v3_add(c->bl_pos, v3_scale(v3_sub(c->pos, c->bl_pos), k));
    c->pos.y = y;
    GroundHit g; /* (on the ground where it is now, between the two lanes) */
    if (world_ground(w, c->pos.x, c->pos.z, y + 2.5f, &g) && fabsf(g.y - y) < 2.5f) c->pos.y = g.y;
}

static void collide(Traffic *t, const World *w, Car *player, int i, f32 dt);

static const World *g_tw; /* (14-12: for traffic_draw - cars on the Ice Planet hidden from below) */
void traffic_update(Traffic *t, const World *w, Car *player, const Vec3 *obst, int nobst, f32 dt) {
    g_tw = w;
    if (TESTENV("BRW_TRAFROAD")) { /* test (17-12): at the start 5 cars spread along that road (both ways) */
        static int done;
        int rd = (int)atof(TESTENV("BRW_TRAFROAD")), k = 0;
        if (!done && rd >= 0 && rd < w->nlroad) {
            done = 1;
            for (int i = 0; i < t->n && k < 5; i++) {
                TrafficCar *c = &t->cars[i];
                if (!c->active || c->patrol || !c->on_lane) continue;
                c->road = rd, c->ls = (f32)(k * (w->lroad[rd].n - 1)) / 5.0f + 1.0f, c->dir = (k & 1) ? -1 : 1, c->bl_t = 0;
                lane_pose(w, c);
                LOG("road test: car %d on road %d at %.1f dir %d", i, rd, c->ls, c->dir);
                k++;
            }
        }
    }
    if (TESTENV("BRW_LOGROAD")) { /* test (17-12): every 2 s where the cars on that road are (sample, direction, height) */
        static f32 lt;
        int rd = (int)atof(TESTENV("BRW_LOGROAD"));
        if ((lt += dt) > 2.0f) {
            lt = 0;
            for (int i = 0; i < t->n; i++) {
                const TrafficCar *c = &t->cars[i];
                if (c->active && !c->patrol && c->road == rd) LOG("road %d: car %d at ls %.1f dir %d, %.0f %.1f %.0f v %.1f", rd, i, c->ls, c->dir, c->pos.x, c->pos.y, c->pos.z, c->speed);
            }
        }
    }
    if (TESTENV("BRW_LOGJAM")) { /* test: every 10 s the cars standing still (> 10 s) */
        static f32 lt;
        if ((lt += dt) > 10.0f) {
            lt = 0;
            int n = 0;
            for (int i = 0; i < t->n; i++) {
                const TrafficCar *c = &t->cars[i];
                if (!c->active || c->patrol || c->st_t < 10.0f) continue;
                n++;
                LOG("jam: car %d at %.0f %.0f still %.0f s (road %d ls %.1f dir %d waited %.1f v %.1f stun %.1f rev %.1f ghost %.1f skid %.1f burn %.1f drv %d)", i, c->pos.x, c->pos.z, c->st_t, c->road, c->ls, c->dir, c->waited, c->speed, c->stun, c->rev_t, c->ghost, c->skid_t, c->burn_t, c->driver);
            }
            LOG("jam: %d cars still", n);
        }
    }
    for (int i = 0; i < t->n; i++) {
        TrafficCar *c = &t->cars[i];
        if (!c->active) continue;
        if (c->hit_t > 0) c->hit_t -= dt;
        if (c->held) { c->speed = 0, c->st_t = 0, c->st_p = c->pos; continue; }
        if (c->tank) { /* too heavy for all that */
            if (c->frozen_t > 0) c->frozen_t = 0, c->hp -= 2;
            if (c->skid_t > 0 && (c->skid_t -= dt) <= 0) c->skid_t = 0, c->hp -= 3;
            c->stun = MIN(c->stun, 0.15f);
            c->bvel = v3_scale(c->bvel, 0.3f), c->bspin *= 0.3f;
        }
        if (c->frozen_t > 0) { /* an ice block: stands still, then melts away with the car */
            c->speed = 0;
            if ((c->frozen_t -= dt) <= 0) { c->frozen_t = 0; c->active = 0; }
            continue;
        }
        if (c->burn_t > 0) { /* on fire: brakes to a stop and burns - then the bang (drive.c: hp 0) */
            if (!c->tank) c->speed *= expf(-3.0f * dt), c->stun = MAX(c->stun, 0.3f);
            if ((c->burn_t -= dt) <= 0) { c->burn_t = 0; traffic_wreck(c); }
        }
        c->roll = fmodf(c->roll + c->speed * dt, 10000.0f);
        { /* 16-12: how long it has stood (nearly) still - a queue far away is recycled */
            f32 sx = c->pos.x - c->st_p.x, sz = c->pos.z - c->st_p.z;
            if (sx * sx + sz * sz > STUCK_MOVE * STUCK_MOVE || c->driver) c->st_p = c->pos, c->st_t = 0;
            else c->st_t += dt;
        }
        settle(c, dt);
        c->knock_t -= dt;
        if (c->shove_t > 0 || c->shove != 0) { /* shoved aside by Redbeard: over it goes, nose first, waits, and comes back */
            c->shove_t -= dt;
            f32 to = c->shove_t > 0 ? (f32)c->shove_s * SHOVE_SIDE : 0.0f, st = (c->shove_t > 0 ? 11.0f : 4.0f) * dt;
            if (c->shove_t > 0) c->stun = MAX(c->stun, 0.3f);
            c->shove += CLAMP(to - c->shove, -st, st);
        }
        if (c->patrol) { /* round and round the base, but brakes, gets knocked about and turns round like the others */
            if (!c->dir) c->dir = 1;
            f32 target = c->cruise * (c->pad_t > 0 ? 1.4f : 1.0f); /* (19-12: a speed pad) */
            if (c->stun > 0) {
                c->stun -= dt;
                target = 0;
            }
            for (int k = 0; k < t->n; k++)
                if (k != i && t->cars[k].active) target = limit_for(w, c, c->fwd, t->cars[k].pos, target);
            if (player) target = limit_for(w, c, c->fwd, player->pos, target);
            for (int k = 0; k < nobst; k++) target = limit_for(w, c, c->fwd, obst[k], target);
            c->waited = (target < 1.0f && c->stun <= 0) ? c->waited + dt : MAX(0.0f, c->waited - dt);
            if (c->waited > 3.5f + (f32)(i % 4) * 0.4f) { /* blocked: turn round and drive the route the other way */
                c->waited = 0;
                blend_start(c, 2.2f);
                c->dir = -c->dir;
            }
            c->speed += CLAMP(target - c->speed, -80.0f * dt, (c->pad_t > 0 ? 60.0f : 25.0f) * dt);
            c->pang += c->dir * MAX(0.0f, c->speed) * dt * patrol_scale(w, c);
            if (w->patrol_sq[c->patrol - 1] < 0 && fabsf(c->pang) >= -w->patrol_sq[c->patrol - 1] && c->pang * (f32)c->dir > 0) { /* the king: at the end - stop, then
                                                                                                  * the other way (in reverse) */
                c->dir = c->pang > 0 ? -1 : 1;
                c->speed = 0;
                c->stun = 1.2f;
            }
            patrol_pose(w, c);
            blend_step(w, c, dt);
            collide(t, w, player, i, dt);
            if (TESTENV("BRW_LOGPATROL")) { /* test: where the patrols are (every second) */
                static int fr[MAX_TRAFFIC];
                if (++fr[i] % 60 == 0) LOG("patrol car %d: %.0f %.0f v %.1f dir %d waited %.1f boff %.1f", c->patrol - 1, c->pos.x, c->pos.z, c->speed, c->dir, c->waited, v3_len(c->boff));
            }
            continue;
        }
        if (c->skid_t > 0 && c->on_lane && !c->tank) { /* slime: lost control - slides on, spinning, the way it is going (now and then another) */
            c->skid_t -= dt;
            c->byaw += c->skid_spin * MIN(1.0f, c->skid_t / 1.2f) * dt; /* whole turns, slowing at the end */
            if ((c->skid_turn -= dt) <= 0) { /* the wheels grip for a moment: off in a new direction */
                f32 a = ((f32)(rnd() % 1000) / 1000.0f - 0.5f) * 2.4f, cs = cosf(a), sn = sinf(a);
                c->skid_v = v3(c->skid_v.x * cs - c->skid_v.z * sn, 0, c->skid_v.x * sn + c->skid_v.z * cs);
                c->skid_turn = 0.6f + (f32)(rnd() % 700) / 1000.0f;
            }
            c->skid_v = v3_scale(c->skid_v, expf(-0.18f * dt));
            Vec3 np = v3_add(c->pos, v3_scale(c->skid_v, dt));
            Vec3 ctr = v3(np.x, np.y + 2.2f, np.z), pn;
            if (world_push_sphere(w, &ctr, 3.0f, 0.5f, &pn)) { /* into a tree / a wall: up in the air, and off the other way */
                Vec3 n = v3_norm(v3(pn.x, 0, pn.z));
                f32 vn = v3_dot(c->skid_v, n);
                if (vn < -2.0f) {
                    c->skid_v = v3_sub(c->skid_v, v3_scale(n, 1.6f * vn));
                    if (c->boff.y < 0.5f) { c->bvel.y = MIN(8.0f + fabsf(vn) * 0.5f, 18.0f); c->hp--; }
                    if (TESTENV("BRW_LOGSKID")) LOG("skid %d: hit a wall at %.0f %.0f (speed %.0f), jumps, hp %d", i, np.x, np.z, fabsf(vn), c->hp);
                }
                np.x = ctr.x, np.z = ctr.z;
            }
            GroundHit g;
            if (world_ground(w, np.x, np.z, c->pos.y + 4.0f, &g)) np.y = g.y;
            if (np.y < w->sea_level - 3.0f) { c->active = 0; continue; } /* slid into the sea */
            c->pos = np;
            c->speed = v3_len(c->skid_v);
            if (TESTENV("BRW_LOGSKID") && ((int)(c->skid_t * 60.0f) % 30) == 0) LOG("skid %d: %.1f %.1f %.1f v %.1f yaw %.2f", i, c->pos.x, c->pos.y, c->pos.z, c->speed, c->byaw);
            if (c->skid_t <= 0) { /* round 40: the end of the slide - it blows up (drive.c: hp 0 = explosion + wreck) */
                c->hp = 0;
                c->skid_t = 0.001f; /* (stays where it slid to until the bang) */
                c->skid_v = v3(0, 0, 0);
                if (TESTENV("BRW_LOGSKID")) LOG("skid %d: over - blows up at %.0f %.0f", i, c->pos.x, c->pos.z);
                continue;
            }
            continue;
        }
        if (!c->on_lane) continue;
        { /* 18-12: Redbeard in the police car with the siren on - everyone near pulls over onto the pavement (people on it
           * or not) and waits there until he is by */
            int want = 0;
            if (t->siren && player && !c->patrol && !c->driver && !c->goal_on && !c->tank) {
                Vec3 d = v3_sub(player->pos, c->pos);
                want = d.x * d.x + d.z * d.z < 75.0f * 75.0f && fabsf(d.y) < 8.0f;
            }
            if (want || c->pull > 0.001f) {
                c->pull = CLAMP(c->pull + (want ? 1.6f : -0.6f) * dt, 0.0f, 1.0f);
                c->speed = MAX(0.0f, c->speed - 30.0f * dt);
                const __typeof__(w->lroad[0]) *r = &w->lroad[c->road];
                c->ls += c->dir * c->speed * dt / 4.0f; /* (rolls to a stop) */
                if (r->loop) {
                    if (c->ls < 0) c->ls += r->n;
                    if (c->ls >= r->n) c->ls -= r->n;
                }
                c->waited = 0, c->rev_t = 0;
                lane_pose(w, c);
                blend_step(w, c, dt);
                collide(t, w, player, i, dt);
                continue;
            }
        }
        Vec3 fwd = c->fwd;
        f32 target = c->cruise * (c->pad_t > 0 ? 1.4f : 1.0f); /* (19-12: a speed pad) */
        if (c->stun > 0) {
            c->stun -= dt;
            target = 0;
        }
        if (c->goal_on || c->side != 0) { /* the ambulance (the governor on his way home): stuck 4 s - back a little, then round whatever it is, in the
                                           * other lane or up on the pavement */
            if (c->goal_on && c->waited > 4.0f && c->rev_t <= 0 && !c->arrived) {
                static const f32 k_side[2] = {-13.0f, 7.0f};
                Vec3 rt = v3(-c->fwd.z, 0, c->fwd.x);
                int pick = c->tries & 1;
                for (int q = 0; q < 2; q++) { /* a side with nothing in the way, else every other one */
                    int sd = (q + c->tries) & 1, clear = 1;
                    for (f32 a = 6.0f; a < 24.0f && clear; a += 6.0f) {
                        Vec3 at = v3_add(c->pos, v3_add(v3_scale(c->fwd, a), v3_scale(rt, k_side[sd] - c->side)));
                        for (int k = 0; k < t->n && clear; k++) clear = k == i || !t->cars[k].active || v3_len(v3_sub(t->cars[k].pos, at)) > 7.0f;
                        for (int k = 0; k < nobst && clear; k++) clear = v3_len(v3_sub(obst[k], at)) > 5.0f;
                        if (player && v3_len(v3_sub(player->pos, at)) < 7.0f) clear = 0;
                    }
                    if (clear) { pick = sd; break; }
                }
                c->side_to = k_side[pick], c->side_t = 4.5f, c->tries++, c->waited = 0;
                c->rev_t = 0.9f;
                c->ghost = 6.0f; /* (a queue of others does not hold it) */
                if (TESTENV("BRW_LOGAMB")) LOG("traffic %d: stuck at %.0f %.0f - backs up and goes round (%s, try %d)", i, c->pos.x, c->pos.z, pick ? "pavement" : "other lane", c->tries);
            }
            if (c->rev_t > 0) {
                c->rev_t -= dt;
                target = -9.0f;
            } else {
                c->side_t -= dt;
                f32 to = c->side_t > 0 ? c->side_to : 0.0f, st = MIN(fabsf(c->speed) * 0.7f + 2.0f, 12.0f) * dt;
                c->side += CLAMP(to - c->side, -st, st);
                if (c->side_t > 0) target = MIN(target, c->cruise * 0.6f);
                if (c->side == 0 && c->side_t < -6.0f) c->tries = 0; /* (well past it) */
            }
        } else if (c->waited > 3.5f + (f32)(i % 4) * 0.4f && c->rev_t <= 0 && !c->driver) { /* stuck: back up a little, then turn round */
            c->rev_t = 0.7f;
            c->waited = 0;
        }
        if (c->rev_t > 0 && !(c->goal_on || c->side != 0)) {
            c->rev_t -= dt;
            target = -7.0f;
            if (c->rev_t <= 0 && !traffic_uturn(t, w, i)) c->waited = 2.0f; /* other lane busy: try again soon */
            if (c->rev_t <= 0) continue;
        }
        c->ghost -= dt;
        if (c->ghost <= 0)
            for (int k = 0; k < t->n; k++)
                if (k != i && t->cars[k].active && t->cars[k].ghost <= 0) {
                    const TrafficCar *o = &t->cars[k];
                    if (o->on_lane && !o->patrol && o->road == c->road && o->dir != c->dir && v3_dot(o->fwd, fwd) < 0.3f) continue; /* (17-12: the other lane
                        * of our own road, coming the other way - in a tight bend, as in the car park, it looked as if it stood in front) */
                    f32 t0 = target;
                    target = limit_for(w, c, fwd, o->pos, target);
                    if (TESTENV("BRW_LOGROAD") && t0 >= 1.0f && target < 1.0f && c->road == (int)atof(TESTENV("BRW_LOGROAD")))
                        LOG("road test: car %d (ls %.1f dir %d) stops for car %d (road %d ls %.1f dir %d) at %.0f %.1f %.0f", i, c->ls, c->dir, k, o->road, o->ls, o->dir, o->pos.x, o->pos.y, o->pos.z);
                }
        if (player) target = limit_for(w, c, fwd, player->pos, target);
        for (int k = 0; k < nobst; k++) {
            f32 t0 = target;
            target = limit_for(w, c, fwd, obst[k], target);
            if (TESTENV("BRW_LOGROAD") && t0 >= 1.0f && target < 1.0f && c->road == (int)atof(TESTENV("BRW_LOGROAD")))
                LOG("road test: car %d stops for obstacle %d at %.0f %.1f %.0f", i, k, obst[k].x, obst[k].y, obst[k].z);
        }
        if (c->goal_on) { /* 19-12: the ambulance slows to a stop at its goal (and stays) */
            if (c->arrived) target = 0;
            else if (c->road == t->groad[c->goal_on - 1]) {
                f32 a = along(w, c->road, c->ls, t->gs[c->goal_on - 1], c->dir) * 4.0f;
                if (a < 60.0f) target = MIN(target, MAX(0.0f, (a - 1.5f) * 0.7f));
                if (a < 3.0f && fabsf(c->speed) < 0.8f) {
                    c->arrived = 1;
                    if (TESTENV("BRW_LOGAMB")) LOG("traffic %d: arrived at %.0f %.0f", i, c->pos.x, c->pos.z);
                }
            }
        }
        c->waited = (target < 1.0f && target > -1.0f && c->stun <= 0) ? c->waited + dt : MAX(0.0f, c->waited - dt);
        if (c->arrived) c->waited = 0; /* (standing on purpose: no backing up) */
        c->speed += CLAMP(target - c->speed, -80.0f * dt, (c->pad_t > 0 ? 60.0f : 25.0f) * dt);

        { /* follow the road: samples are ~4 units apart; junctions: now and then turn off; ends: on to the road there, or round */
            const __typeof__(w->lroad[0]) *r = &w->lroad[c->road];
            int s0 = (int)floorf(c->ls);
            c->ls += c->dir * c->speed * dt / 4.0f;
            c->turn_cd -= dt;
            if (r->loop) {
                if (c->ls < 0) c->ls += r->n;
                if (c->ls >= r->n) c->ls -= r->n;
            } else if (c->ls < 0 || c->ls > (f32)r->n - 1.001f) {
                int e = c->ls < 0 ? 0 : 1, nr = r->end_road[e];
                blend_start(c, 1.1f);
                if (nr >= 0) { /* through the junction onto the road it meets, left or right (never into a short dead end) */
                    c->road = nr;
                    c->ls = (f32)r->end_s[e];
                    c->dir = (rnd() & 1) ? 1 : -1;
                    if (!w->lroad[nr].loop) { /* an open main road: towards its far end with room to drive */
                        const __typeof__(w->lroad[0]) *m = &w->lroad[nr];
                        if (c->ls < 8.0f) c->dir = 1;
                        else if (c->ls > (f32)m->n - 9.0f) c->dir = -1;
                    }
                    c->turn_cd = 4.0f;
                    if (c->goal_on) c->dir = goal_dir(t, w, c); /* (19-12: the ambulance: the way to its goal) */
                    if (TESTENV("BRW_LOGTRAF")) LOG("traffic %d: end of road %d -> road %d at %d dir %d", i, (int)(r - w->lroad), nr, (int)c->ls, c->dir);
                } else { /* a dead end (the castle gate, the desert town): a U-turn to the left, slowly */
                    c->ls = e ? (f32)r->n - 1.001f : 0.0f;
                    c->dir = -c->dir;
                    c->speed *= 0.35f;
                    c->bl_t = c->bl_dur = 2.2f;
                    if (TESTENV("BRW_LOGTRAF")) LOG("traffic %d: dead end of road %d, U-turn", i, (int)(r - w->lroad));
                }
            }
            if ((c->turn_cd <= 0 || c->goal_on) && !c->patrol && c->road == (int)(r - w->lroad)) { /* junctions passed this step */
                int s1 = (int)floorf(c->ls), n = r->n;
                for (int k = s0, guard = 0; k != s1 && c->road == (int)(r - w->lroad) && guard < 8; guard++) {
                    k += c->dir;
                    int kk = r->loop ? ((k % n) + n) % n : k;
                    for (int j = 0; j < w->ntj; j++) {
                        const __typeof__(w->tj[0]) *tj = &w->tj[j];
                        if (tj->main != c->road || tj->s != kk) continue;
                        if (c->goal_on) { /* (19-12: the ambulance turns off only towards its goal) */
                            if (tj->side < 0 || tj->side >= 16 || t->rdist[c->goal_on - 1][tj->side] >= t->rdist[c->goal_on - 1][c->road]) continue;
                        } else if (!road_open(w, tj->side) || (rnd() % 3) != 0) continue;
                        blend_start(c, 1.1f); /* turn off here (one time in three) */
                        c->road = tj->side;
                        c->ls = tj->end ? (f32)w->lroad[tj->side].n - 1.001f : 0.0f;
                        c->dir = tj->end ? -1 : 1;
                        c->turn_cd = 4.0f;
                        if (TESTENV("BRW_LOGTRAF")) LOG("traffic %d: turns off road %d at %d into road %d", i, tj->main, kk, tj->side);
                        break;
                    }
                    if (r->loop ? ((k % n) + n) % n == ((s1 % n) + n) % n : k == s1) break;
                    if (k < -2 || k > n + 2) break;
                }
            }
            lane_pose(w, c);
            blend_step(w, c, dt);
        }
        collide(t, w, player, i, dt);
    }
}

/* never on top of other traffic; bumps with Redbeard's car (both sides react) */
static void collide(Traffic *t, const World *w, Car *player, int i, f32 dt) {
    f32 fk = MIN(dt * 60.0f, 2.0f); /* (this runs every frame: what a touch adds must not grow with the frame rate) */
    TrafficCar *c = &t->cars[i];
    Vec3 fwd = c->fwd;
    /* hard separation from other traffic (never overlap) */
    for (int k = 0; k < t->n; k++) {
        TrafficCar *o = &t->cars[k];
        if (k == i || !o->active || o->held) continue; /* never on top of each other (also when squeezing past) */
        Vec3 d = v3_sub(c->pos, o->pos);
        if (fabsf(d.y) > DECK_H) continue; /* (on the ramp over the road, another floor, the planet over the island) */
        d.y = 0;
        f32 dd = v3_dot(d, d);
        if (dd < (2 * CAR_R) * (2 * CAR_R) && dd > 1e-4f) { /* back off along our own lane */
            f32 back = 2 * CAR_R - sqrtf(dd);
            if (v3_dot(d, fwd) < 0) {
                route_back(w, c, back);
                c->speed = 0; /* (16-12: only the one behind stops - both stopping every frame at a junction (side by side, neither
                               * braking for the other, so never impatient either) stood for ever: the queue at -1395, 50) */
            }
        }
    }
    /* bump with the player's car: push the player out, AI waits a moment */
    f32 reach = CAR_R * (1.0f + (player && player->scale > 1.0f ? player->scale : 1.0f)) * (fabsf(c->shove) > 5.0f ? 0.78f : 1.0f); /* (pushed aside: room to get by) */
    int hop = 0;
    if (player && player->scale <= 1.0f && v3_dist2_xz(player->pos, c->pos) < reach * reach && fabsf(player->pos.y - c->pos.y) < DECK_H) hop = car_hops(player, c->pos);
    if (hop == 2) { /* down on its roof: it is pressed down and rocks */
        player->bump = MAX(player->bump, 12.0f), player->bump_car = 1;
        if (c->boff.y < 0.5f) c->bvel.y = MAX(c->bvel.y, 5.0f);
        c->stun = MAX(c->stun, 1.0f);
    }
    if (hop && TESTENV("BRW_HOPCAR")) LOG("hop: over car %d%s, %.1f up, speed %.0f", i, hop == 2 ? " (on its roof)" : "", player->pos.y - c->pos.y, player->speed);
    if (player && !hop && fabsf(player->pos.y - c->pos.y) < DECK_H * (player->scale > 1.0f ? player->scale : 1.0f)) {
        Vec3 d = v3_sub(player->pos, c->pos);
        d.y = 0;
        f32 dd = v3_dot(d, d);
        if (dd < reach * reach && dd > 1e-4f) {
            f32 dist = sqrtf(dd);
            Vec3 n = v3_scale(d, 1.0f / dist);
            player->blocked = 1; /* (a car in his way: the stuck-push may help him free) */
            if (fabsf(player->speed) > 1.2f) { /* (14-12: from a crawl, was 3) */
                f32 sp = fabsf(player->speed);
                if (sp > 8.0f) {
                    player->bump = MAX(player->bump, sp);
                    player->bump_car = 1;
                    /* both cars react: the AI car is knocked away, hops and spins; ours bounces back */
                    f32 k = player->scale > 1.0f ? 2.0f : 1.0f;
                    if (c->knock_t <= 0) { /* (one knock at a time - pressed on for longer it is pushed, below) */
                        c->bvel = v3_add(c->bvel, v3(-n.x * sp * 0.45f * k, 0, -n.z * sp * 0.45f * k));
                        if (c->boff.y < 0.5f) c->bvel.y = MAX(c->bvel.y, MIN(4.0f + sp * 0.18f, 14.0f) * k);
                        c->bspin += (v3_dot(v3_cross(fwd, n), v3(0, 1, 0)) > 0 ? 1.0f : -1.0f) * sp * 0.06f * k;
                    }
                    c->knock_t = 0.35f;
                    if (player->on_ground) player->vy = MAX(player->vy, MIN(2.0f + sp * 0.08f, 6.0f));
                }
                f32 over = reach - dist;
                if (sp <= 16.0f && (c->on_lane || c->patrol)) { /* pushing slowly: Redbeard's car is the stronger - it shoves the other one
                                                  * along its lane (forward, or back if he comes from in front) instead of sticking */
                    f32 al = -v3_dot(n, fwd); /* >0: he pushes it forwards */
                    /* 14-12: stronger - a real shove each touch (it slides away ahead of him), he hardly slows */
                    route_back(w, c, -(al >= -0.3f ? 1.0f : -1.0f) * (over * 1.3f + (0.25f + sp * 0.03f) * fk) * (c->on_lane ? 4.0f : 1.0f)); /* (lane: in samples of 4) */
                    c->bvel.x -= n.x * 3.0f * fk, c->bvel.z -= n.z * 3.0f * fk; /* (and it rocks) */
                    if (c->on_lane && !c->tank) { /* and it is turned aside, off the road on the side it is already on: he gets by */
                        Vec3 rt = v3(-fwd.z, 0, fwd.x);
                        if (c->shove_t <= 0 && fabsf(c->shove) < 1.0f) {
                            c->shove_s = v3_dot(rt, n) > 0.35f ? -1 : 1; /* (he is well over on its right: to the left) */
                            for (int q = 0; q < 2; q++) { /* not into a wall or over an edge */
                                Vec3 a = v3_add(c->pos, v3(0, 2.0f, 0)), b = v3_add(a, v3_scale(rt, (f32)c->shove_s * (SHOVE_SIDE + 2.0f)));
                                GroundHit g;
                                if (world_raycast(w, a, b) > 0.99f && world_ground(w, b.x, b.z, a.y + 1.0f, &g) && g.y > c->pos.y - 2.5f) break;
                                c->shove_s = (s8)-c->shove_s;
                            }
                        }
                        c->shove_t = 2.5f;
                    }
                    player->pos = v3_add(player->pos, v3_scale(n, over * 0.1f * fk));
                } else {
                    player->pos = v3_add(player->pos, v3_scale(n, over));
                }
                if (player->scale > 1.0f) { /* the giant car: they go up in flames */
                    if (sp > 8.0f) traffic_wreck(c), c->hero_hit = 1;
                    player->speed *= 0.9f;
                } else {
                    player->speed = sp > 16.0f ? -player->speed * 0.3f : player->speed * powf(0.95f, fk); /* (slow: he keeps pushing) */
                }
                if (c->stun <= 0 && sp > 15.0f) c->hp--, c->hero_hit = 1; /* rammed */
                c->stun = 1.5f;
            } else if (v3_dot(d, fwd) > 0) { /* player standing still: the AI car must not push into it */
                if (!route_back(w, c, reach - dist)) {
                    c->pos = v3_sub(c->pos, v3_scale(fwd, reach - dist));
                }
            }
            c->speed = 0;
        }
    }
}

void traffic_add_patrols(Traffic *t, const World *w) {
    for (int k = 0; k < w->npatrol && t->n < MAX_TRAFFIC; k++) {
        TrafficCar *c = &t->cars[t->n++];
        memset(c, 0, sizeof *c);
        c->patrol = k + 1;
        c->pang = (f32)k * 2.0f;
        c->cruise = c->speed = 26.0f;
        c->model = carvis_find(w->patrol_grp[k] == 14 ? "kk" : w->patrol_grp[k] == 18 ? "bb" : w->patrol_grp[k] == 11 ? "rk" : "gb");
        if (w->patrol_sq[k] < 0) c->cruise = c->speed = 9.0f; /* (the king: slowly in his yard) */
        if (c->model < 0) c->model = 0;
        c->hp = 2;
        c->active = 1;
        c->fwd = v3(1, 0, 0);
        c->pos = w->patrol_c[k];
        if (TESTENV("BRW_SITES")) LOG("patrol %d: %.0f %.0f r %.0f sq %.0f", k, w->patrol_c[k].x, w->patrol_c[k].z, w->patrol_r[k], w->patrol_sq[k]);
    }
}

int traffic_place_near(Traffic *t, const World *w, int i, Vec3 ctr, f32 lo, f32 hi, Vec3 cam_fwd) {
    if (i < 0 || i >= t->n || !w->nlane) return 0;
    for (int tries = 0; tries < 60; tries++) {
        TrafficCar n = t->cars[i];
        lane_place(w, &n, (int)(rnd() % (u32)w->nlane));
        n.dir = (rnd() & 1) ? 1 : -1;
        lane_pose(w, &n);
        Vec3 e = v3_sub(n.pos, ctr);
        f32 dd = e.x * e.x + e.z * e.z;
        if (dd < lo * lo || dd > hi * hi || fabsf(e.y) > 30.0f) continue;
        if (tries < 40 && (e.x * cam_fwd.x + e.z * cam_fwd.z) > 0.2f * sqrtf(dd)) continue; /* (behind the camera if it can) */
        int close = 0;
        for (int j = 0; j < t->n && !close; j++)
            close = j != i && t->cars[j].active && v3_len(v3_sub(t->cars[j].pos, n.pos)) < 20.0f;
        if (close) continue;
        n.active = 1, n.speed = n.cruise, n.stun = n.waited = n.ghost = n.rev_t = 0, n.st_t = 0, n.st_p = n.pos, n.pull = 0;
        t->cars[i] = n;
        return 1;
    }
    return 0;
}

/* a car put somewhere else on the roads: whole again, driving, no grudge left over from before */
static void car_fresh(TrafficCar *c) {
    c->active = 1;
    if (!c->gov && c->civ) c->model = c->civ - 1, c->civ = 0; /* (it was the governor's / the king's) */
    if (!c->gov) c->hp = 2; /* (22-12: the governor's car keeps its damage) */
    c->speed = c->cruise;
    c->stun = c->waited = c->ghost = c->rev_t = 0;
    c->frozen_t = 0;
    c->burn_t = 0;
    c->skid_t = 0;
    c->boff = c->bvel = v3(0, 0, 0);
    c->pull = 0;
    c->shove = c->shove_t = c->knock_t = 0;
    c->dents = c->hit_t = 0; /* (a recycled wreck: no tumble, no grudge left over) */
    c->byaw = c->bspin = 0;
    c->honked = c->angry = 0;
    c->hero_hit = 0;
    c->st_p = c->pos, c->st_t = 0;
}

/* the road he is on is never empty for long: with fewer than FILL_MIN moving cars on it round him, the car furthest from him (one
 * standing in a queue first) is taken off its road and put on his, on its way to him, where he does not see it appear */
#define FILL_MIN 3
#define FILL_NEAR 300.0f /* this far along the road counts as round him */
#define FILL_WAIT 2.0f   /* seconds between two cars */
void traffic_fill_road(Traffic *t, const World *w, Vec3 me, Vec3 eye, Vec3 cam_fwd, f32 dt) {
    static f32 look_t, empty_t;
    if ((look_t += dt) < 0.5f) return;
    f32 el = look_t;
    look_t = 0;
    int rd = -1, at = 0;
    f32 bd = 45.0f * 45.0f;
    for (int r = 0; r < w->nlroad; r++) { /* his road: the nearest one at his height */
        if (r == w->ip_lroad || !road_open(w, r)) continue;
        for (int i = 0; i < w->lroad[r].n; i++) {
            Vec3 d = v3_sub(w->lane[w->lroad[r].first + i], me);
            f32 dd = d.x * d.x + d.z * d.z;
            if (dd < bd && fabsf(d.y) < 10.0f) bd = dd, rd = r, at = i;
        }
    }
    if (rd < 0) { empty_t = 0; return; }
    int n = 0, len = w->lroad[rd].n, loop = w->lroad[rd].loop;
    for (int i = 0; i < t->n; i++) {
        const TrafficCar *c = &t->cars[i];
        if (!c->active || !c->on_lane || c->patrol || c->road != rd || c->st_t > 6.0f) continue;
        f32 a = (c->ls - (f32)at) * (f32)c->dir; /* < 0: on its way to him */
        if (loop) a -= (f32)len * roundf(a / (f32)len);
        a *= 4.0f;
        n += a < 60.0f && a > -FILL_NEAR; /* (one that has driven past is gone) */
    }
    if (TESTENV("BRW_LOGFILL")) { /* (test: moving cars he can meet, twice a second) */
        int near = 0;
        for (int i = 0; i < t->n; i++) near += t->cars[i].active && t->cars[i].on_lane && fabsf(t->cars[i].speed) > 3.0f && v3_len(v3_sub(t->cars[i].pos, me)) < 90.0f;
        LOG("traffic near: %d (his road %d: %d)", near, rd, n);
        if (atoi(TESTENV("BRW_LOGFILL")) > 1) return; /* (2 = only count) */
    }
    empty_t = n < FILL_MIN ? empty_t + el : 0;
    if (empty_t < (n ? FILL_WAIT : 0.5f)) return;
    int best = -1;
    f32 bs = 0;
    for (int i = 0; i < t->n; i++) {
        const TrafficCar *c = &t->cars[i];
        if (!c->active || !c->on_lane || c->patrol || c->driver || c->goal_on || c->amb || c->gov || c->tank || c->resc || c->road == w->ip_lroad || c->burn_t > 0 || c->frozen_t > 0) continue;
        Vec3 d = v3_sub(c->pos, me);
        f32 dl = v3_len(d);
        if (dl < 110.0f || (c->road == rd && dl < FILL_NEAR)) continue;
        if (dl < 320.0f && v3_dot(d, cam_fwd) > 0.25f * dl && world_raycast(w, eye, v3_add(c->pos, v3(0, 3, 0))) >= 1.0f) continue; /* (he sees it) */
        f32 sc = dl + (c->st_t > 6.0f ? 400.0f : 0.0f);
        if (sc > bs) bs = sc, best = i;
    }
    if (best < 0) return;
    int side = (rnd() & 1) ? 1 : -1;
    for (int q = 0; q < 24; q++) { /* 110 - 330 along the road, either way */
        int dir = (q & 1) ? side : -side, k = at - dir * (28 + (q >> 1) * 5);
        if (loop) k = (k % len + len) % len;
        else if (k < 1 || k > len - 2) continue;
        TrafficCar c = t->cars[best];
        c.road = rd, c.ls = (f32)k, c.dir = dir, c.bl_t = 0, c.side = c.side_to = c.side_t = 0, c.pull = 0;
        lane_pose(w, &c);
        Vec3 d = v3_sub(c.pos, me);
        f32 dl = v3_len(d);
        if (dl < 70.0f) continue; /* (a winding road) */
        if (dl < 260.0f && v3_dot(d, cam_fwd) > 0.25f * dl && world_raycast(w, eye, v3_add(c.pos, v3(0, 3, 0))) >= 1.0f) continue;
        int close = 0;
        for (int j = 0; j < t->n && !close; j++) close = j != best && t->cars[j].active && v3_len(v3_sub(t->cars[j].pos, c.pos)) < 35.0f;
        if (close) continue;
        if (TESTENV("BRW_LOGFILL")) LOG("traffic fill: road %d has %d, car %d from road %d (%.0f away) -> %.0f away", rd, n, best, t->cars[best].road, v3_len(v3_sub(t->cars[best].pos, me)), dl);
        car_fresh(&c);
        t->cars[best] = c;
        empty_t = 0;
        return;
    }
}

void traffic_recycle(Traffic *t, const World *w, Vec3 player, Vec3 cam_fwd) {
    static int k;
    if (!t->n) return;
    k = (k + 1) % t->n;
    TrafficCar *c = &t->cars[k];
    Vec3 d = v3_sub(c->pos, player);
    if (c->on_lane && c->road == w->ip_lroad && w->ip_lroad >= 0) { /* an Ice Planet car: back on its road when it was wrecked
                                                                     * (out of his sight: far along the ring, or he is not up there) */
        if (c->active || c->driver) return;
        const __typeof__(w->lroad[0]) *r = &w->lroad[w->ip_lroad];
        for (int tries = 0; tries < 8; tries++) {
            TrafficCar n = *c;
            n.ls = (f32)(rnd() % (u32)r->n);
            n.dir = (rnd() & 1) ? 1 : -1;
            lane_pose(w, &n);
            if (v3_len(v3_sub(n.pos, player)) < 150.0f) continue;
            int close = 0;
            for (int j = 0; j < t->n && !close; j++)
                close = j != k && t->cars[j].active && v3_len(v3_sub(t->cars[j].pos, n.pos)) < 30.0f;
            if (close) continue;
            ice_car_reset(&n);
            *c = n;
            return;
        }
        return;
    }
    if (c->patrol || c->driver || c->goal_on || c->tank || c->resc || c->held) return; /* (19-12: not the ambulance on its way) */
    f32 d2 = d.x * d.x + d.z * d.z;
    int stuck = 0;
    if (c->active && c->on_lane && c->st_t > STUCK_TIME && d2 > STUCK_FAR * STUCK_FAR) { /* a queue: only where he does not see it */
        f32 dl = sqrtf(d2), dot = (d.x * cam_fwd.x + d.z * cam_fwd.z) / dl;
        stuck = dot < 0.25f || dl > 320.0f;
    }
    if (c->active && d2 < 430.0f * 430.0f && !stuck) return;
    for (int tries = 0; tries < 16; tries++) { /* somewhere on the roads 170-380 away (a stuck one: 120-300), out of his view */
        TrafficCar n = *c;
        if (!n.on_lane || !w->nlane) return;
        lane_place(w, &n, (int)(rnd() % (u32)w->nlane));
        n.dir = (rnd() & 1) ? 1 : -1;
        lane_pose(w, &n);
        Vec3 e = v3_sub(n.pos, player);
        f32 dd = e.x * e.x + e.z * e.z;
        f32 lo = stuck ? 120.0f : 170.0f, hi = stuck ? 300.0f : 380.0f;
        if (dd < lo * lo || dd > hi * hi) continue;
        if (tries < 12 && dd < 260.0f * 260.0f && (e.x * cam_fwd.x + e.z * cam_fwd.z) > 0.25f * sqrtf(dd)) continue; /* in front of him: not popping up */
        if (stuck && v3_len(v3_sub(n.pos, c->pos)) < 150.0f) continue; /* (not back into the same queue) */
        int crowd = 0, close = 0; /* never pile them up: room around it and few cars in the area */
        for (int j = 0; j < t->n && !close; j++) {
            const TrafficCar *o = &t->cars[j];
            if (j == k || !o->active) continue;
            f32 ox = o->pos.x - n.pos.x, oz = o->pos.z - n.pos.z, od = ox * ox + oz * oz;
            close = od < 35.0f * 35.0f;
            crowd += od < 120.0f * 120.0f;
        }
        if (close || crowd >= 5) continue;
        if (t->allow_cr && t->cr_model >= 0 && n.model != t->cr_model && !n.amb && !n.gov && !n.taxi && (rnd() % 3) == 0) { /* a pirate in Redbeard's racer */
            int taken = 0;
            for (int j = 0; j < t->n; j++) taken |= t->cars[j].active && t->cars[j].model == t->cr_model;
            if (!taken) n.model = t->cr_model;
        }
        car_fresh(&n);
        if (TESTENV("BRW_LOGJAM") && stuck) LOG("traffic %d: stuck %.0f s at %.0f %.0f (%.0f away) -> %.0f %.0f", k, c->st_t, c->pos.x, c->pos.z, sqrtf(d2), n.pos.x, n.pos.z);
        *c = n;
        return;
    }
}

Mat4 traffic_matrix(const TrafficCar *c) {
    Vec3 f = c->fwd;
    f32 yaw = c->byaw + CLAMP(c->shove * 0.075f, -0.6f, 0.6f);
    if (yaw != 0) { /* spun by a crash, pushed aside */
        f32 cs = cosf(yaw), sn = sinf(yaw);
        f = v3(f.x * cs - f.z * sn, 0, f.x * sn + f.z * cs);
    }
    Vec3 s = v3_cross(f, v3(0, 1, 0));
    Vec3 p = v3_add(c->pos, c->boff);
    if (c->frozen_t > 0 && c->frozen_t < ICE_MELT) p.y -= (1.0f - c->frozen_t / ICE_MELT) * 4.2f; /* melting: sinks away */
    f32 k = c->gov ? GOV_CAR_K : 1.0f; /* (the governor's: bigger than the others) */
    Mat4 m = {{f.x * k, f.y * k, f.z * k, 0, 0, k, 0, 0, s.x * k, s.y * k, s.z * k, 0, p.x, p.y, p.z, 1}};
    return m;
}

void traffic_draw(const Traffic *t, const Mat4 *vp, Vec3 eye, f32 max_dist) {
    for (int i = 0; i < t->n; i++) {
        const TrafficCar *c = &t->cars[i];
        if (!c->active) continue;
        Vec3 d = v3_sub(c->pos, eye);
        if (v3_dot(d, d) > max_dist * max_dist || !frustum_sphere(vp, c->pos, 8.0f) || world_planet_hides(g_tw, eye, c->pos)) continue;
        Mat4 m = traffic_matrix(c);
        const CarVis *cv = carvis_get(c->model);
        if (c->tank) carvis_turret(c->tank_yaw);
        if (cv) carvis_spin(-c->roll / MAX(cv->radius, 0.5f)); /* the wheels roll */
        if (c->hit_t > 0 && ((int)(c->hit_t * 20.0f) & 1) == 0) /* round 50: just struck - flashes white */
            carvis_draw_ex(cv, carvis_flash_body(c->model), c->driver || c->eaten_t > 0 ? NULL : cv, NULL, &m);
        else if (c->driver || c->amb || c->eaten_t > 0) /* the driver got out: an empty car (the ambulance: its driver is a figure, ambulance.c) */
            carvis_draw(carvis_get(c->model), &m, 0);
        else if (c->taxi && carvis_find(TAXI_DRIVER) >= 0)
            carvis_draw_as(carvis_get(c->model), carvis_get(carvis_find(TAXI_DRIVER)), &m);
        else if (c->model == t->cr_model && t->pirate_drv >= 0) /* Redbeard's racer, a pirate at the wheel */
            carvis_draw_as(carvis_get(c->model), carvis_get(t->pirate_drv), &m);
        else
            carvis_draw(carvis_get(c->model), &m, 1);
    }
}

void traffic_blue_lamps(const Traffic *t, Vec3 eye, f32 now) {
    for (int i = 0; i < t->n; i++) {
        const TrafficCar *c = &t->cars[i];
        if (!c->active || !(c->amb || c->resc) || v3_dist2_xz(c->pos, eye) > 400.0f * 400.0f) continue;
        const CarVis *cv = carvis_get(c->model);
        Mat4 m = traffic_matrix(c);
        blue_lamps(cv, &m, now + (f32)i * 0.37f);
    }
}

const char *traffic_driver(const Traffic *t, int k) {
    if (k < 0 || k >= t->n) return "";
    if (t->cars[k].taxi) return TAXI_DRIVER;
    if (t->cars[k].model == t->cr_model && t->pirate_drv >= 0) return carvis_get(t->pirate_drv)->prefix;
    const CarVis *cv = carvis_get(t->cars[k].model);
    if (cv && !strcmp(cv->prefix, "ip")) return "cc"; /* (the ice buggy: Commander Cold drives it) */
    return cv ? cv->prefix : "";
}

int traffic_overlaps(const Traffic *t, f32 d, const Vec3 *p) {
    int n = 0;
    for (int i = 0; i < t->n; i++) {
        if (!t->cars[i].active) continue;
        for (int k = i + 1; k < t->n; k++)
            if (t->cars[k].active && v3_len(v3_sub(t->cars[i].pos, t->cars[k].pos)) < d) n++;
        if (p && v3_len(v3_sub(t->cars[i].pos, *p)) < d) n++;
    }
    return n;
}

int traffic_nearest(const Traffic *t, Vec3 p, f32 range) {
    int best = -1;
    f32 bd = range * range;
    for (int i = 0; i < t->n; i++) {
        if (!t->cars[i].active || t->cars[i].held) continue;
        Vec3 d = v3_sub(t->cars[i].pos, p);
        f32 dd = v3_dot(d, d);
        if (dd < bd) { bd = dd; best = i; }
    }
    return best;
}
