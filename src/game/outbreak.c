/* The army against the zombies - see outbreak.h; how a soldier fights: peds.c (Ped.hunt) */
#include "outbreak.h"
#include "kaijufoe.h"
#include "military.h"
#include "../platform/platform.h"
#include "../audio/audio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { O_IDLE, O_OUT, O_LEAVE };
#define UNITS 2
#if defined(__3DS__) && !defined(BRW_N3DS)
#define MEN 2
#else
#define MEN 4
#endif
#define MAN_HP 14          /* (each bite takes 1) */
#define CRUISE 13.0f
#define FIG_IN 185.0f      /* the soldiers are figures this near Redbeard, further off only a number */
#define FIG_OUT 210.0f
#define HUNT 75.0f         /* a soldier goes for a zombie this near him ... */
#define HUNT_STOP 195.0f   /* ... or this near when the tank can get no closer */
#define GUN_R 60.0f
#define GUN_CD 3.4f
#define GUN_TURN 0.9f
#define FAR_R 85.0f        /* the zombies out there: shot this near a tank, one every FAR_T seconds ... */
#define FAR_T 1.4f
#define SWEEP_T 8.0f       /* ... and one every SWEEP_T wherever it is (other soldiers, on foot) */
#define LOST_T 45.0f       /* a lost tank: the next one after this long */
#define MAN_T 25.0f        /* a lost soldier */

typedef struct {
    int ti, men, sol[MEN], old_model;
    f32 old_cruise, wait, goal_t, cool, warn, far_t, look_t, man_t;
    int on_foot, targ; /* no road closer / the gun's zombie (figure), -1 */
    Vec3 goal, bad;    /* bad: could not get at the zombies there - for bad_t s others first; foot_t: how long it has stood */
    f32 bad_t, foot_t;
} Unit;
static struct { int st; f32 clock, sweep, t; Unit u[UNITS]; int ch; } O;

f32 outbreak_clock(f32 t, int zombies, f32 dt) { return MAX(0.0f, zombies >= MIN(OUTBREAK_N, zombie_max() - 5) ? t + dt : t - 2.0f * dt); }

static void unit_reset(Unit *u) {
    memset(u, 0, sizeof *u);
    u->ti = u->targ = -1, u->men = MEN;
    for (int k = 0; k < MEN; k++) u->sol[k] = -1;
}
void outbreak_init(void) {
    memset(&O, 0, sizeof O);
    O.ch = -1;
    for (int q = 0; q < UNITS; q++) unit_reset(&O.u[q]);
}
static TrafficCar *tank_of(Play *p, int q) {
    int ti = O.u[q].ti;
    if (ti < 0 || ti >= p->traffic->n) return NULL;
    TrafficCar *c = &p->traffic->cars[ti];
    return c->active && c->tank == q + 2 ? c : NULL;
}
static void slot_back(Unit *u, TrafficCar *c) {
    c->tank = 0, c->goal_on = c->arrived = 0;
    c->model = u->old_model, c->cruise = u->old_cruise;
    u->ti = -1;
}
void outbreak_tank_lost(TrafficCar *tc) {
    if (tc->tank == KFOE_TANK) { kaijufoe_lost(tc); return; }
    int q = tc->tank - 2;
    if (q < 0 || q >= UNITS) return;
    slot_back(&O.u[q], tc);
    O.u[q].wait = LOST_T, O.u[q].men = MEN;
    LOG("outbreak: tank %d lost", q);
}
static int hunted(const Ped *o) { return o->active && o->zombie && o->hp > 0 && o->state != PED_DEAD && o->rise_t <= 0; }

/* the nearest zombie to `from`, figure or number (not where the other tank is already going) */
static int nearest(const Play *p, Vec3 from, const Vec3 *other, const Vec3 *bad, Vec3 *out) {
    f32 bd = 1e18f;
    for (int i = 0; i < MAX_PEDS + zombie_far_n(); i++) {
        if (i < MAX_PEDS && !hunted(&p->peds->p[i])) continue;
        Vec3 z = i < MAX_PEDS ? p->peds->p[i].a.pos : zombie_far_at(i - MAX_PEDS);
        f32 d = v3_dist2_xz(z, from);
        if (other && v3_dist2_xz(z, *other) < 70.0f * 70.0f) d = d * 4.0f + 1e4f;
        if (bad && v3_dist2_xz(z, *bad) < 60.0f * 60.0f) d = d * 4.0f + 1e6f;
        if (d < bd) bd = d, *out = z;
    }
    return bd < 1e17f;
}

/* a traffic car becomes the tank, on a road out of Redbeard's sight */
static int send_tank(Play *p, int q) {
    Traffic *t = p->traffic;
    Unit *u = &O.u[q];
    int best = -1, near = TESTENV("BRW_OUTBREAK_NEAR") != NULL;
    f32 bd = 0;
    for (int i = 0; i < t->n; i++) {
        const TrafficCar *c = &t->cars[i];
        if (!c->on_lane || c->patrol || c->driver || c->shot || c->burn_t > 0 || c->frozen_t > 0 || c->amb || c->gov || c->tank || c->resc || c->taxi || c->goal_on || c->eaten_t > 0) continue;
        if (c->road == p->w->ip_lroad || c->model == t->cr_model) continue;
        f32 d = v3_dist_xz(c->pos, p->me);
        if (d > bd) bd = d, best = i;
    }
    if (best < 0) return 0;
    TrafficCar keep = t->cars[best];
    if (!traffic_place_near(t, p->w, best, p->me, near ? 40.0f : 110.0f, near ? 100.0f : 320.0f, p->cam_fwd)) return 0;
    TrafficCar *c = &t->cars[best];
    c->tank = (u8)(q + 2), c->model = military_vis(), c->hp = MIL_HP, c->cruise = CRUISE, c->speed = 0, c->hero_hit = 0, c->tank_yaw = 0;
    u->ti = best, u->old_model = keep.model, u->old_cruise = keep.cruise;
    u->goal_t = 0, u->cool = 2.0f, u->warn = 0, u->on_foot = 0, u->targ = -1, u->men = MEN, u->bad_t = u->foot_t = 0, u->far_t = FAR_T, u->man_t = MAN_T;
    LOG("outbreak: tank %d from %.0f %.0f", q, c->pos.x, c->pos.z);
    return 1;
}

static Vec3 beside(const Play *p, const TrafficCar *c, int k) {
    Vec3 s = v3(-c->fwd.z, 0, c->fwd.x);
    Vec3 at = v3_add(c->pos, v3_add(v3_scale(s, k & 1 ? 6.8f : -6.8f), v3_scale(c->fwd, k < 2 ? 2.0f : -5.0f)));
    at.y = play_ground_y(p->w, at);
    return at;
}
static int hidden(const Play *p, Vec3 at) {
    Vec3 d = v3_sub(at, p->me);
    return d.x * p->cam_fwd.x + d.z * p->cam_fwd.z < 0.1f * sqrtf(d.x * d.x + d.z * d.z);
}

/* the soldiers: figures near Redbeard, else only how many they are */
static void men(Play *p, Unit *u, const TrafficCar *c, f32 dt) {
    Peds *ps = p->peds;
    int figs = 0;
    for (int k = 0; k < MEN; k++) {
        if (u->sol[k] < 0) continue;
        Ped *o = &ps->p[u->sol[k]];
        if (!o->active || o->cop != 2 || o->state == PED_DEAD || o->hp <= 0) { u->sol[k] = -1, u->men = MAX(0, u->men - 1); continue; }
        figs++;
    }
    f32 far = v3_dist_xz(c->pos, p->me);
    if (u->men < MEN && far > FIG_IN && (u->man_t -= dt) <= 0) u->men++, u->man_t = MAN_T;
    for (int k = 0; k < MEN; k++) {
        if (u->sol[k] < 0) {
            Vec3 at = beside(p, c, k);
            if (figs >= u->men || far > FIG_IN || (far < 100.0f && !hidden(p, at) && O.st == O_OUT && u->goal_t > 0)) continue;
            u->sol[k] = peds_spawn_soldier(ps, at, atan2f(-c->fwd.z, c->fwd.x), MAN_HP);
            figs += u->sol[k] >= 0;
            continue;
        }
        Ped *o = &ps->p[u->sol[k]];
        if (v3_dist_xz(o->a.pos, p->me) > FIG_OUT) { o->active = 0, u->sol[k] = -1; continue; }
        o->goal = beside(p, c, k), o->goal_yaw = atan2f(-c->fwd.z, c->fwd.x), o->hostile = 0;
        if (o->hunt && !hunted(&ps->p[o->hunt - 1])) o->hunt = 0;
        if (v3_dist_xz(o->a.pos, o->goal) > 40.0f && !o->hunt && v3_dist_xz(o->a.pos, p->me) > 70.0f && hidden(p, o->a.pos) && hidden(p, o->goal))
            o->a.pos = v3_add(o->goal, v3(0, 0.3f, 0)), o->a.vel = v3(0, 0, 0); /* (held up by a wall) */
    }
    if ((u->look_t -= dt) > 0) return;
    u->look_t = 0.4f;
    for (int k = 0; k < MEN; k++) { /* each his own zombie, if there are enough */
        if (u->sol[k] < 0) continue;
        Ped *o = &ps->p[u->sol[k]];
        f32 r = u->on_foot ? HUNT_STOP : HUNT, bd = r * r;
        int was = o->hunt;
        o->hunt = 0;
        for (int i = 0; i < MAX_PEDS && O.st == O_OUT; i++) {
            const Ped *z = &ps->p[i];
            f32 d = v3_dist2_xz(z->a.pos, o->a.pos);
            if (d >= bd || !hunted(z) || fabsf(z->a.pos.y - o->a.pos.y) > 25.0f) continue;
            if (i + 1 == was) d *= 0.6f;
            for (int j = 0; j < MEN; j++) if (j != k && u->sol[j] >= 0 && ps->p[u->sol[j]].hunt == i + 1) d = d * 1.8f + 60.0f;
            if (d < bd) bd = d, o->hunt = (u8)(i + 1);
        }
    }
}

static void gun(Play *p, Unit *u, TrafficCar *c, f32 dt) {
    const World *w = p->w;
    u->cool -= dt;
    Vec3 from = v3_add(c->pos, v3(0, 5.0f, 0));
    if (u->warn <= 0 && u->cool < 1.0f && (u->targ < 0 || p->frame % 20 == 0)) { /* the nearest one it can see - never one beside Redbeard */
        f32 bd = GUN_R * GUN_R;
        u->targ = -1;
        for (int i = 0; i < MAX_PEDS && O.st == O_OUT; i++) {
            const Ped *z = &p->peds->p[i];
            f32 d = v3_dist2_xz(z->a.pos, c->pos);
            if (d >= bd || d < 13.0f * 13.0f || !hunted(z) || fabsf(z->a.pos.y - c->pos.y) > 12.0f || v3_dist2_xz(z->a.pos, p->me) < 12.0f * 12.0f) continue;
            if (world_raycast(w, from, v3_add(z->a.pos, v3(0, 3.0f, 0))) > 0.96f) bd = d, u->targ = i;
        }
    }
    if (u->targ >= 0 && !hunted(&p->peds->p[u->targ])) u->targ = -1, u->warn = 0;
    f32 want = 0;
    Vec3 to = c->pos;
    if (u->targ >= 0) {
        to = v3_add(p->peds->p[u->targ].a.pos, v3(0, 1.6f, 0));
        want = military_wrap(atan2f(-(to.z - c->pos.z), to.x - c->pos.x) - atan2f(-c->fwd.z, c->fwd.x));
        c->stun = MAX(c->stun, 0.1f); /* (it stands while it shoots) */
    }
    f32 diff = military_wrap(want - c->tank_yaw);
    c->tank_yaw = military_wrap(c->tank_yaw + CLAMP(diff, -GUN_TURN * dt, GUN_TURN * dt));
    if (u->targ < 0) return;
    if (u->warn > 0) {
        if ((u->warn -= dt) > 0) return;
        military_shell(p, c, to);
        u->cool = GUN_CD, u->warn = 0;
        if (TESTENV("BRW_LOGOUTBREAK")) LOG("outbreak: a tank fires at zombie %d", u->targ);
    } else if (u->cool <= 0 && fabsf(diff) < 0.08f) u->warn = 0.4f;
}

/* the road's nearest point to z (z itself if it is near one) */
Vec3 outbreak_by_road(const World *w, Vec3 z) {
    f32 bd = 260.0f * 260.0f;
    Vec3 at = z;
    for (int r = 0; r < w->nlroad; r++)
        for (int i = 0; i < w->lroad[r].n && r != w->ip_lroad; i += 2) {
            Vec3 q = w->lane[w->lroad[r].first + i];
            f32 d = v3_dist2_xz(q, z);
            if (d < bd && fabsf(q.y - z.y) < 45.0f) bd = d, at = q;
        }
    return bd < 50.0f * 50.0f ? z : at;
}
static void drive_on(Play *p, int q, TrafficCar *c, f32 dt) { /* to the nearest zombie, wherever it is */
    Unit *u = &O.u[q];
    u->bad_t -= dt;
    u->foot_t = u->on_foot && fabsf(c->speed) < 2.0f && u->targ < 0 ? u->foot_t + dt : 0.0f;
    if ((u->goal_t -= dt) > 0) return;
    u->goal_t = 2.0f;
    const TrafficCar *o = tank_of(p, 1 - q);
    Vec3 z;
    if (!nearest(p, c->pos, o ? &O.u[1 - q].goal : NULL, u->bad_t > 0 ? &u->bad : NULL, &z)) return;
    if (u->foot_t > 8.0f) { u->bad = z, u->bad_t = 40.0f, u->foot_t = 0; return; }
    if (v3_dist_xz(z, u->goal) > 22.0f || !c->goal_on) {
        if (traffic_goto(p->traffic, p->w, u->ti, outbreak_by_road(p->w, z))) u->goal = z, u->on_foot = 0;
        else { /* no road there: the soldiers go for it if it is near, else somebody else first */
            u->on_foot = 1;
            if (v3_dist_xz(z, c->pos) > FAR_R) u->bad = z, u->bad_t = 40.0f, u->goal_t = 0.3f;
        }
    }
    if (c->goal_on && c->arrived) u->on_foot = 1;
}

static void far_ones(Play *p, f32 dt) {
    int n = zombie_far_n();
    for (int q = 0; q < UNITS; q++) {
        Unit *u = &O.u[q];
        const TrafficCar *c = tank_of(p, q);
        if (!c || (u->far_t -= dt) > 0) continue;
        u->far_t = 0.2f;
        for (int k = 0; k < n; k++)
            if (v3_dist2_xz(zombie_far_at(k), c->pos) < FAR_R * FAR_R) { zombie_far_kill(p->peds, k), n--, u->far_t = FAR_T; break; }
        if (u->far_t >= FAR_T || !u->on_foot) continue;
        for (int i = 0; i < MAX_PEDS; i++) { /* a figure too far off for him to see, where the soldiers cannot get at it */
            Vec3 z = p->peds->p[i].a.pos;
            if (!hunted(&p->peds->p[i]) || v3_dist2_xz(z, c->pos) > FAR_R * FAR_R || v3_dist2_xz(z, p->me) < 110.0f * 110.0f) continue;
            peds_npc_src = 1;
            peds_hurt(p->peds, i, 99, v3_norm(v3(z.x - c->pos.x, 0, z.z - c->pos.z)), 5.0f);
            peds_npc_src = 0;
            u->far_t = 4.0f;
            break;
        }
    }
    if ((O.sweep -= dt) <= 0) {
        O.sweep = SWEEP_T * 36.0f / (f32)MAX(36, p->peds->nzombie); /* (a horde: more soldiers out there) */
        if (n) zombie_far_kill(p->peds, (int)play_rnd(0, (f32)n - 0.01f));
    }
}

static void rumble(Play *p) { /* the nearest tank's engine */
    const TrafficCar *b = NULL;
    f32 bd = 130.0f;
    for (int q = 0; q < UNITS; q++) {
        const TrafficCar *c = tank_of(p, q);
        f32 d = c ? v3_dist_xz(c->pos, p->me) : 1e9f;
        if (d < bd) bd = d, b = c;
    }
    f32 v = b && p->sfx->engine ? 0.5f * (1.0f - bd / 130.0f) : 0.0f;
    if (v > 0.01f) {
        f32 pt = 0.42f + 0.012f * fabsf(b->speed);
        if (O.ch < 0 || !snd_playing(O.ch)) O.ch = snd_play(p->sfx->engine, v, pt, 0, 1);
        snd_set(O.ch, v, pt, play_pan_of(p, b->pos));
    } else if (O.ch >= 0) snd_stop(O.ch), O.ch = -1;
}

void outbreak_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    if (!p->traffic || military_vis() < 0) return;
    if (O.st == O_IDLE) {
        O.clock = outbreak_clock(O.clock, ps->nzombie, dt);
        if (TESTENV("BRW_OUTBREAK") && p->frame == atoi(TESTENV("BRW_OUTBREAK"))) O.clock = OUTBREAK_T; /* test: the fifteen minutes are up in this frame */
        if (O.clock < OUTBREAK_T) return;
        for (int q = 0; q < UNITS; q++) unit_reset(&O.u[q]);
        O.st = O_OUT, O.clock = 0, O.sweep = 20.0f;
        ps->zombie_hunt = 1;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, "[TANK][ZOMBIE] THE ARMY IS HUNTING THE ZOMBIES!");
        p->cmb->msg_t = 5.0f;
        LOG("outbreak: the army comes (%d zombies)", ps->nzombie);
    }
    if (O.st == O_OUT && !ps->nzombie) {
        O.st = O_LEAVE, O.t = 0, ps->zombie_hunt = 0;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, "[TANK][STAR] ALL THE ZOMBIES ARE GONE!");
        p->cmb->msg_t = 5.0f;
        LOG("outbreak: all the zombies are gone");
        for (int q = 0; q < UNITS; q++) {
            TrafficCar *c = tank_of(p, q);
            if (c) traffic_goal_off(p->traffic, O.u[q].ti), c->cruise = 14.0f;
        }
    }
    int left = 0;
    for (int q = 0; q < UNITS; q++) {
        Unit *u = &O.u[q];
        TrafficCar *c = tank_of(p, q);
        if (!c) {
            u->ti = -1;
            for (int k = 0; k < MEN; k++) { /* its soldiers stay where they are until he is away from them */
                if (u->sol[k] < 0) continue;
                Ped *o = &ps->p[u->sol[k]];
                if (!o->active || o->cop != 2 || o->hp <= 0 || o->state == PED_DEAD) u->sol[k] = -1;
                else if (v3_dist_xz(o->a.pos, p->me) > 90.0f || (O.st == O_LEAVE && hidden(p, o->a.pos))) o->active = 0, u->sol[k] = -1;
                else o->hunt = 0, o->goal = o->a.pos, o->goal_yaw = o->a.yaw, left++;
            }
            if (O.st == O_OUT && (u->wait -= dt) <= 0) { u->wait = 1.0f; send_tank(p, q); }
            continue;
        }
        if (O.st == O_LEAVE) {
            f32 far = v3_dist_xz(c->pos, p->me);
            O.t += dt;
            if (far > 260.0f || (hidden(p, c->pos) && far > (O.t > 120.0f ? 45.0f : 110.0f))) {
                for (int k = 0; k < MEN; k++) if (u->sol[k] >= 0) ps->p[u->sol[k]].active = 0, u->sol[k] = -1;
                c->hp = 2;
                slot_back(u, c);
                continue;
            }
        } else drive_on(p, q, c, dt);
        left++;
        gun(p, u, c, dt);
        men(p, u, c, dt);
    }
    if (O.st == O_OUT) far_ones(p, dt);
    else if (!left) O.st = O_IDLE, LOG("outbreak: the army is home");
    rumble(p);
    if (TESTENV("BRW_LOGOUTBREAK") && p->frame % 60 == 0)
        for (int q = 0; q < UNITS; q++) {
            const Unit *u = &O.u[q];
            const TrafficCar *c = tank_of(p, q);
            int f = 0;
            for (int k = 0; k < MEN; k++) f += u->sol[k] >= 0;
            if (c && O.st == O_OUT) for (int i = 0; i < MAX_PEDS; i++) if (hunted(&ps->p[i]) && v3_dist_xz(ps->p[i].a.pos, u->goal) < 3.0f) LOG("outbreak:   goal is z%d state %d y %.0f slimed %.1f serve %d", i, ps->p[i].state, ps->p[i].a.pos.y, ps->p[i].slimed_t, ps->p[i].zserve);
            if (c) LOG("outbreak: state %d, tank %d at %.0f %.0f v %.1f (%.0f from him) goal %.0f %.0f on foot %d, %d of %d soldiers here, %d zombies", O.st, q, c->pos.x, c->pos.z, c->speed, v3_dist_xz(c->pos, p->me), u->goal.x, u->goal.z, u->on_foot, f, u->men, ps->nzombie);
        }
}
