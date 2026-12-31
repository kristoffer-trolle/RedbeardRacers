/* The police and the tank against the Brickosaurus - see kaijufoe.h */
#include "kaijufoe.h"
#include "kaiju.h"
#include "lang.h"
#include "military.h"
#include "outbreak.h"
#include "police.h"
#include "../platform/platform.h"
#include "../audio/audio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIRST 15.0f       /* the first one, after it came ashore */
#define STAND_POLICE 46.0f
#define STAND_TANK 66.0f
#define GUN_R 110.0f
#define GUN_CD 3.2f
#define GUN_TURN 0.9f
#define TANK_HP 40
#define LEFT_T 25.0f      /* both officers down: the car drives off after this long */

static struct {
    int ti, tank, next_tank, crew[2], out, told, cruise_on, ch;
    f32 wait, goal_t, cool, warn, left_t, cruise;
    Vec3 goal;
} F;

void kaijufoe_init(void) {
    memset(&F, 0, sizeof F);
    F.ti = F.crew[0] = F.crew[1] = F.ch = -1, F.wait = FIRST;
}
static int ours(const TrafficCar *c) { return c->tank == KFOE_TANK || c->resc == KFOE_POLICE; }
int kaijufoe_car(const Traffic *t) { return F.ti >= 0 && F.ti < t->n && t->cars[F.ti].active && t->cars[F.ti].hp > 0 && ours(&t->cars[F.ti]) ? F.ti : -1; }
void kaijufoe_lost(TrafficCar *c) {
    if (!ours(c)) return;
    c->tank = c->resc = 0, c->goal_on = c->arrived = 0, c->cruise = F.cruise; /* (its look comes back when it is recycled: TrafficCar.civ) */
    F.ti = -1;
    LOG("kaijufoe: the %s is gone", F.tank ? "tank" : "police car");
}

static int send(Play *p, Vec3 at) {
    Traffic *t = p->traffic;
    int vis = F.next_tank ? military_vis() : police_vis(), best = -1;
    f32 bd = 0;
    if (vis < 0) { F.next_tank = !F.next_tank; return 0; }
    for (int i = 0; i < t->n; i++) { /* the one furthest from him */
        const TrafficCar *c = &t->cars[i];
        if (!c->on_lane || c->patrol || c->driver || c->shot || c->burn_t > 0 || c->frozen_t > 0 || c->amb || c->gov || c->tank || c->resc || c->taxi || c->goal_on || c->held || c->eaten_t > 0) continue;
        if (c->road == p->w->ip_lroad || c->model == t->cr_model) continue;
        f32 d = v3_dist_xz(c->pos, p->me);
        if (d > bd) bd = d, best = i;
    }
    if (best < 0) return 0;
    Vec3 road = outbreak_by_road(p->w, at);
    TrafficCar was = t->cars[best];
    if (!traffic_place_near(t, p->w, best, road, 100.0f, 260.0f, p->cam_fwd) && !traffic_place_near(t, p->w, best, road, 75.0f, 420.0f, p->cam_fwd)) return 0;
    TrafficCar *c = &t->cars[best];
    if (F.next_tank) c->tank = KFOE_TANK; else c->resc = KFOE_POLICE;
    if (!traffic_goto(t, p->w, best, road)) { *c = was; return 0; }
    if (!c->civ) c->civ = (s16)(was.model + 1);
    F.ti = best, F.tank = F.next_tank, F.next_tank = !F.next_tank, F.cruise = was.cruise;
    F.crew[0] = F.crew[1] = -1, F.out = 0, F.goal_t = 2.0f, F.goal = at, F.cool = 1.0f, F.warn = 0, F.left_t = 0;
    c->model = vis, c->hp = F.tank ? TANK_HP : 4, c->cruise = F.tank ? 18.0f : 27.0f, c->hero_hit = 0, c->tank_yaw = 0;
    LOG("kaijufoe: a %s comes from %.0f %.0f (%.0f away)", F.tank ? "tank" : "police car", c->pos.x, c->pos.z, v3_dist_xz(c->pos, at));
    if (!(F.told & (1 << F.tank))) {
        F.told |= 1 << F.tank;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, "%s", F.tank ? T("[TANK][DRAGON] THE MILITARY ATTACKS THE BRICKOSAURUS!") : T("[POLICE][DRAGON] THE POLICE ATTACK THE BRICKOSAURUS!"));
        p->cmb->msg_t = 3.5f;
    }
    return 1;
}

static void siren(Play *p, const TrafficCar *c) {
    f32 v = c && !F.tank && !F.out ? 0.5f * CLAMP(1.0f - v3_dist_xz(c->pos, p->me) / 200.0f, 0.0f, 1.0f) : 0.0f;
    if (v > 0.01f && p->sfx->siren) {
        if (F.ch < 0 || !snd_playing(F.ch)) F.ch = snd_play(p->sfx->siren, v, 1.0f, 0, 1);
        snd_set(F.ch, v, 1.0f, play_pan_of(p, c->pos));
    } else if (F.ch >= 0) snd_stop(F.ch), F.ch = -1;
}
static int crew(Play *p, int on) { /* how many are left; far from him, or when it is over and he looks away, they go home */
    int n = 0;
    for (int m = 0; m < 2; m++) {
        if (F.crew[m] < 0) continue;
        Ped *o = &p->peds->p[F.crew[m]];
        if (!o->active || !o->bait || o->hp <= 0 || o->state == PED_DEAD) { F.crew[m] = -1; continue; }
        Vec3 d = v3_sub(o->a.pos, p->me);
        if (v3_dist_xz(o->a.pos, p->me) > 230.0f || (!on && d.x * p->cam_fwd.x + d.z * p->cam_fwd.z < 0)) { o->active = 0, F.crew[m] = -1; continue; }
        n++;
    }
    return n;
}
static void gun(Play *p, TrafficCar *c, Vec3 at, f32 dt) {
    Vec3 to = v3_add(at, v3(0, 26.0f, 0));
    f32 want = military_wrap(atan2f(-(at.z - c->pos.z), at.x - c->pos.x) - atan2f(-c->fwd.z, c->fwd.x)), diff = military_wrap(want - c->tank_yaw);
    c->tank_yaw = military_wrap(c->tank_yaw + CLAMP(diff, -GUN_TURN * dt, GUN_TURN * dt));
    if ((F.cool -= dt) > 0 || fabsf(diff) > 0.1f || v3_dist_xz(at, c->pos) > GUN_R) return;
    if (world_raycast(p->w, v3_add(c->pos, v3(0, 5.0f, 0)), to) < 0.85f) { F.cool = 0.5f; return; }
    military_shell_giant(p, c, to);
    F.cool = GUN_CD;
}

void kaijufoe_update(Play *p, f32 dt, int on, Vec3 at) {
    Traffic *t = p->traffic;
    if (!t) return;
    int ti = kaijufoe_car(t), men = crew(p, on);
    if (ti < 0 && F.ti >= 0) { /* (recycled or taken without a word) */
        if (F.ti < t->n) kaijufoe_lost(&t->cars[F.ti]);
        F.ti = -1;
    }
    if (ti < 0) {
        siren(p, NULL);
        if (!on) { F.wait = FIRST, F.told = 0; return; }
        if ((F.wait -= dt) <= 0) F.wait = men ? 5.0f : send(p, at) ? KFOE_EVERY : 3.0f;
        return;
    }
    F.wait = MAX(F.wait - dt, 8.0f); /* (one at a time; the next one a little after this one is gone) */
    TrafficCar *c = &t->cars[ti];
    siren(p, c);
    if (c->held) return;
    f32 d = v3_dist_xz(c->pos, at);
    if (!on) { /* it is over: home */
        Vec3 q = v3_sub(c->pos, p->me);
        c->goal_on = c->arrived = 0, c->cruise = 14.0f;
        if (v3_dist_xz(c->pos, p->me) > 230.0f || (q.x * p->cam_fwd.x + q.z * p->cam_fwd.z < 0 && v3_dist_xz(c->pos, p->me) > 70.0f)) c->model = c->civ ? c->civ - 1 : c->model, c->civ = 0, c->hp = 2, kaijufoe_lost(c);
        return;
    }
    if (d < (F.tank ? STAND_TANK : STAND_POLICE)) {
        c->stun = MAX(c->stun, 0.12f);
        if (!F.tank && !F.out && fabsf(c->speed) < 3.0f) {
            Vec3 s = v3_cross(c->fwd, v3(0, 1, 0));
            for (int m = 0; m < 2; m++) {
                Vec3 q = v3_add(c->pos, v3_scale(s, m ? 4.0f : -4.0f));
                q.y = play_ground_y(p->w, q);
                F.crew[m] = peds_spawn_bait(p->peds, q, atan2f(-(at.z - q.z), at.x - q.x), 1);
            }
            F.out = 1;
            LOG("kaijufoe: %d officers get out, %.0f from it", (F.crew[0] >= 0) + (F.crew[1] >= 0), d);
        }
    } else if ((F.goal_t -= dt) <= 0) {
        F.goal_t = 2.0f;
        if (v3_dist_xz(F.goal, at) > 20.0f) {
            int g = c->goal_on;
            if (traffic_goto(t, p->w, ti, outbreak_by_road(p->w, at))) F.goal = at;
            else c->goal_on = g;
        }
    }
    if (F.tank) gun(p, c, at, dt);
    else if (F.out && !men && (F.left_t += dt) > LEFT_T) traffic_goal_off(t, ti), kaijufoe_lost(c);
}
