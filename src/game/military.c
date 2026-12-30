/* The military: the tank, its gun and the soldiers beside it (see military.h) */
#include "military.h"
#include "giga.h"
#include "kaiju.h"
#include "outbreak.h"
#include "race.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include "atmos.h"
#include "carbuild.h"
#include "carvis.h"
#include "icons.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { M_IDLE, M_CALLED, M_OUT, M_LEAVE }; /* nobody / on the way to a road near him / after him / going home */
#define TANK_CRUISE 9.0f
#define TANK_SEE 75.0f     /* the turret follows him this close ... */
#define TANK_FIRE 62.0f    /* ... and the gun fires */
#define TANK_KEEP 26.0f    /* it stops this far from him when it sees him */
#define TURN_RATE 0.6f     /* radians a second: running round it beats it */
#define OWN_TURN 1.7f
#define OWN_AIM 0.3f       /* radians either side (17 degrees) */
#define OWN_AIM_R 90.0f
#define FIRE_CD 3.8f
#define OWN_CD 1.4f
#define SHELL_V 52.0f
#define SHELL_R 8.0f       /* its blast */
#define SHELL_DMG 11.0f    /* of Redbeard's 30 at the most */
#define SHELL_CAR 4.0f
#define KING_DMG 6.0f      /* the king's cannon ball */
#define KING_CAR 1.4f
#define SOLDIER_HP 6
#define SOLDIER_FIGHT 48.0f
#define MIL_LOSE 330.0f
#define BARREL 8.6f        /* the muzzle from the turret's middle */
#define NSHELL 6

static struct {
    int st, ti, vis, last_kills, nk, sol[MIL_SOLDIERS], old_model, beaten, ch, tries;
    double kt[MIL_RING], clock, last;
    f32 t, cool, goal_t, own_cd, own_yaw, old_cruise, warn_t, lost_t;
    Vec3 goal;
    struct { Vec3 p, v; f32 t; int own; } sh[NSHELL];
} M = {.ti = -1, .vis = -1, .ch = -1};

int military_due(const double *t, int n, double now) {
    int a = 0, b = 0, c = 0;
    for (int i = 0; i < n; i++) {
        double d = now - t[i];
        a += d < 60.0, b += d < 120.0, c += d < 180.0;
    }
    return a >= 15 || b >= 25 || c >= 35;
}

void military_init(Arena *a) {
    (void)a;
    memset(&M, 0, sizeof M);
    M.vis = carbuild_make_tank();
    M.ti = M.ch = -1;
    M.last = -1e9;
    for (int k = 0; k < MIL_SOLDIERS; k++) M.sol[k] = -1;
}
int military_vis(void) { return M.vis; }
int military_is_tank(int vis) { return M.vis >= 0 && vis == M.vis; }
f32 military_own_yaw(void) { return M.own_yaw; }

f32 military_wrap(f32 a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}
#define wrap military_wrap
static int tank_alive(const Traffic *t) { return M.ti >= 0 && M.ti < t->n && t->cars[M.ti].tank && t->cars[M.ti].active; }

/* the slot is an ordinary car again */
static void slot_back(TrafficCar *c) {
    c->tank = 0, c->goal_on = c->arrived = 0;
    c->model = M.old_model, c->cruise = M.old_cruise;
    M.ti = -1;
}

/* a traffic car becomes the tank, on a road out of his sight, with a way to him */
static int send_tank(Play *p) {
    Traffic *t = p->traffic;
    int best = -1;
    f32 bd = 0;
    for (int i = 0; i < t->n; i++) { /* the one furthest off */
        const TrafficCar *c = &t->cars[i];
        if (!c->on_lane || c->patrol || c->driver || c->shot || c->burn_t > 0 || c->frozen_t > 0 || c->amb || c->gov || c->tank || c->resc || c->taxi || c->goal_on) continue;
        if (c->road == p->w->ip_lroad || c->model == t->cr_model) continue;
        f32 d = v3_dist_xz(c->pos, p->me);
        if (d > bd) bd = d, best = i;
    }
    if (best < 0) return 0;
    TrafficCar keep = t->cars[best];
    int near = TESTENV("BRW_MIL_NEAR") != NULL;
    if (!traffic_place_near(t, p->w, best, p->me, near ? 40.0f : 95.0f, near ? 90.0f : 210.0f, p->cam_fwd)) return 0;
    TrafficCar *c = &t->cars[best];
    M.old_model = c->model, M.old_cruise = c->cruise;
    c->tank = 1, c->model = M.vis, c->hp = MIL_HP, c->cruise = TANK_CRUISE, c->speed = 0, c->hero_hit = 0;
    if (!traffic_goto(t, p->w, best, p->me)) { *c = keep; return 0; }
    Vec3 to = v3_sub(p->me, c->pos);
    if (++M.tries < 16 && to.x * c->fwd.x + to.z * c->fwd.z < 0) { *c = keep; return 0; } /* (heading the other way: another road, if there is one) */
    M.tries = 0;
    M.ti = best, M.goal = p->me, M.goal_t = 0;
    c->tank_yaw = 0;
    return 1;
}

/* soldier k's place beside the tank */
static Vec3 beside(const Play *p, const TrafficCar *c, int k) {
    Vec3 s = v3(-c->fwd.z, 0, c->fwd.x);
    Vec3 q = v3_add(c->pos, k == 2 ? v3_scale(c->fwd, -10.0f) : v3_add(v3_scale(s, k ? 6.8f : -6.8f), v3_scale(c->fwd, 1.0f)));
    q.y = play_ground_y(p->w, q);
    return q;
}

static void shell(Vec3 at, Vec3 dir, int own) {
    int k = 0;
    for (int i = 1; i < NSHELL; i++) if (M.sh[i].t < M.sh[k].t) k = i;
    M.sh[k].p = at, M.sh[k].v = v3_scale(dir, SHELL_V), M.sh[k].t = 2.2f, M.sh[k].own = own;
}

/* where the turret's gun ends, and which way it points; aim: the height is taken from it */
static Vec3 muzzle(const Mat4 *car, f32 yaw, Vec3 *dir) {
    const CarVis *cv = carvis_get(M.vis);
    Mat4 bm = carvis_body_xf(cv, car);
    Vec3 l = v3(cosf(yaw), 0, -sinf(yaw)), c = v3_add(cv->turret_at, v3(0, 0.75f, 0));
    Vec3 a = m4_point(&bm, c), b = m4_point(&bm, v3_add(c, v3_scale(l, BARREL)));
    *dir = v3_norm(v3_sub(b, a));
    return b;
}

static void bang_out(Play *p, Vec3 at, Vec3 dir) {
    f32 near = CLAMP(1.0f - v3_dist_xz(at, p->me) / 200.0f, 0.15f, 1.0f);
    if (p->sfx->boom) snd_play(p->sfx->boom, 0.8f * near, 1.5f, play_pan_of(p, at), 0);
    combat_gunsmoke(p->cmb, v3_add(at, v3_scale(dir, 0.5f)), dir);
}

static void burst(Play *p, Vec3 at, int own) { /* own 1: Redbeard's, 2: at the zombies (hurts nobody else), 3: the king's */
    Combat *c = p->cmb;
    Peds *ps = p->peds;
    if (own == 1) { play_blast(p, at, 12.0f, 1.5f); race_blast(at); return; }
    combat_explode_big(c, at, 1.3f);
    if (own == 4) { kaiju_shelled(at); own = 2; }
    f32 d = v3_dist_xz(at, p->me), near = CLAMP(1.0f - d / 180.0f, 0.1f, 1.0f);
    if (p->sfx->boom) snd_play(p->sfx->boom, near, 0.8f, play_pan_of(p, at), 0);
    if (own != 2 && d < SHELL_R && fabsf(p->me.y - at.y) < 7.0f && c->dead_t <= 0 && !ps->hero_safe) {
        f32 k = 1.0f - 0.7f * d / SHELL_R; /* (never the whole of him: SHELL_DMG at the most) */
        if (p->pl->in_car) c->car_hp -= (own ? KING_CAR : SHELL_CAR) * k, c->car_hurt_t = 0.4f;
        else combat_damage(c, (own ? KING_DMG : SHELL_DMG) * k);
        combat_kick(c, 0.6f, 0.7f, 0.3f);
        if (TESTENV("BRW_LOGMIL")) LOG("military: a shell hit Redbeard (%.1f away, %.1f), health %.1f", d, SHELL_DMG * k, c->hp);
    }
    peds_npc_src = 1, peds_area_src = 1;
    for (int k = 0; k < MAX_PEDS; k++) {
        const Ped *o = &ps->p[k];
        Vec3 q = v3_sub(o->a.pos, at);
        f32 l = sqrtf(q.x * q.x + q.z * q.z) + 1e-3f;
        if (o->active && o->state != PED_DEAD && !o->guide && o->cop != 2 && (own != 2 || o->zombie) && !(own == 3 && (o->army || (o->post && p->w->posts[o->post - 1].group == 11))) && l < SHELL_R * 0.75f && fabsf(q.y) < 6.0f) peds_hurt(ps, k, own == 2 ? 5 : 2, v3(q.x / l, 0, q.z / l), 26.0f);
    }
    peds_npc_src = 0, peds_area_src = 0;
    for (int b = 0; b < p->w->nbrk && own != 2; b++) {
        Vec3 q = v3_sub(p->w->brk[b].p, at);
        if (v3_len(q) < SHELL_R * 0.7f) smash_prop(p->w, b, v3_norm(v3(q.x, 0.5f, q.z)), 30.0f);
    }
}

static void shells_update(Play *p, f32 dt) {
    for (int k = 0; k < NSHELL; k++) {
        if (M.sh[k].t <= 0) continue;
        Vec3 a = M.sh[k].p, b = v3_add(a, v3_scale(M.sh[k].v, dt));
        int own = M.sh[k].own, hit = 0;
        if (own == 4) { /* (only the giant stops it) */
            hit = kaiju_inside(b, 0.5f);
            M.sh[k].p = b, M.sh[k].t -= dt;
            if (hit || M.sh[k].t <= 0) M.sh[k].t = 0, burst(p, b, 4);
            continue;
        }
        f32 r = world_raycast(p->w, a, b);
        if (r < 0.999f) b = v3_add(a, v3_scale(v3_sub(b, a), r)), hit = 1;
        if ((!own || own == 3) && v3_len(v3_sub(b, v3_add(p->me, v3(0, 2.0f, 0)))) < (p->pl->in_car ? 4.5f : 2.4f)) hit = 1;
        for (int i = 0; own && i < MAX_PEDS && !hit; i++) {
            const Ped *o = &p->peds->p[i];
            hit = o->active && o->state != PED_DEAD && !peds_loyal(p->peds, i) && (own == 1 || (own == 2 && o->zombie)) && v3_len(v3_sub(b, v3_add(o->a.pos, v3(0, 2.0f, 0)))) < 2.4f;
        }
        for (int i = 0; i < p->traffic->n && !hit && own != 2; i++) {
            const TrafficCar *c = &p->traffic->cars[i];
            hit = c->active && (own == 3 ? !c->gov : own || !c->tank) && v3_len(v3_sub(b, v3_add(c->pos, v3(0, 2.0f, 0)))) < 4.5f;
        }
        if (own == 1 && (race_near(b, 4.5f) || kaiju_inside(b, 0.5f))) hit = 1;
        M.sh[k].p = b, M.sh[k].t -= dt;
        if (hit || M.sh[k].t <= 0) M.sh[k].t = 0, burst(p, b, own);
    }
}

static int soldiers_left(const Peds *ps) {
    int n = 0;
    for (int k = 0; k < MIL_SOLDIERS; k++) {
        int s = M.sol[k];
        if (s < 0) continue;
        const Ped *o = &ps->p[s];
        if (!o->active || o->cop != 2 || o->state == PED_DEAD || o->hp <= 0) M.sol[k] = -1;
        else n++;
    }
    return n;
}
static void soldiers_gone(Peds *ps) {
    for (int k = 0; k < MIL_SOLDIERS; k++) {
        if (M.sol[k] >= 0 && ps->p[M.sol[k]].active && ps->p[M.sol[k]].cop == 2) ps->p[M.sol[k]].active = 0;
        M.sol[k] = -1;
    }
}

static void count_kills(Play *p) {
    int all = p->peds->kills - p->peds->zkills, n = all - M.last_kills; /* (nobody minds the zombies) */
    M.last_kills = all;
    if (n <= 0 || world_dungeon(p->w, p->me) || p->me.y < -60.0f) return; /* (not for what he does in the dungeon or the mine) */
    for (; n > 0; n--) {
        if (M.nk == MIL_RING) memmove(M.kt, M.kt + 1, sizeof M.kt[0] * (MIL_RING - 1)), M.nk--;
        M.kt[M.nk++] = M.clock;
    }
}

static void gun(Play *p, TrafficCar *c, f32 dt) {
    M.cool -= dt;
    Vec3 d = v3_sub(p->me, c->pos);
    f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
    int can = M.st == M_OUT && dl < TANK_SEE && fabsf(d.y) < 25.0f && p->cmb->dead_t <= 0 && !p->peds->hero_safe;
    f32 hull = atan2f(-c->fwd.z, c->fwd.x), want = can ? wrap(atan2f(-d.z, d.x) - hull) : 0.0f, diff = wrap(want - c->tank_yaw);
    c->tank_yaw = wrap(c->tank_yaw + CLAMP(diff, -TURN_RATE * dt, TURN_RATE * dt));
    if (!can) { M.warn_t = 0; return; }
    Mat4 m = traffic_matrix(c);
    Vec3 dir, at = muzzle(&m, c->tank_yaw, &dir), to = v3_add(p->me, v3(0, 1.6f, 0));
    int sees = world_raycast(p->w, v3_add(c->pos, v3(0, 5.0f, 0)), v3_add(p->me, v3(0, 2.6f, 0))) >= 0.98f;
    if (sees && dl < TANK_KEEP) c->stun = MAX(c->stun, 0.1f); /* (near enough: it stands and shoots) */
    if (M.warn_t > 0) { /* the muzzle glows a moment, then it fires - straight ahead, wherever he has run to */
        if ((M.warn_t -= dt) > 0) return;
        dir = v3_norm(v3(dir.x, CLAMP((to.y - at.y) / MAX(dl - BARREL, 6.0f), -0.45f, 0.45f), dir.z));
        shell(at, dir, 0);
        bang_out(p, at, dir);
        M.cool = FIRE_CD, M.warn_t = 0;
        if (TESTENV("BRW_LOGMIL")) LOG("military: the tank fires (%.0f away, turret %.2f)", dl, c->tank_yaw);
        return;
    }
    if (M.cool <= 0 && sees && dl < TANK_FIRE && dl > BARREL && fabsf(diff) < 0.12f) M.warn_t = 0.55f;
}

static void all_over(Play *p) {
    soldiers_gone(p->peds);
    if (tank_alive(p->traffic)) { p->traffic->cars[M.ti].hp = 2; slot_back(&p->traffic->cars[M.ti]); }
    M.ti = -1, M.st = M_IDLE;
}

void military_update(Play *p, f32 dt) {
    Traffic *t = p->traffic;
    Peds *ps = p->peds;
    if (M.vis < 0 || !t) return;
    M.clock += dt;
    M.own_cd -= dt;
    count_kills(p);
    shells_update(p, dt);
    if (p->pl->in_car && military_is_tank(p->pl->vis)) { /* his own: the turret follows the camera */
        f32 want = wrap(atan2f(-p->cam_fwd.z, p->cam_fwd.x) - p->pl->car.yaw), diff = wrap(want - M.own_yaw);
        M.own_yaw = wrap(M.own_yaw + CLAMP(diff, -OWN_TURN * dt, OWN_TURN * dt));
    } else M.own_yaw = 0;
    if (TESTENV("BRW_MILITARY") && p->frame == atoi(TESTENV("BRW_MILITARY"))) { M.st = M_CALLED, M.t = 60.0f; }
    if (TESTENV("BRW_MIL_KILLS") && p->frame == 60) ps->kills += atoi(TESTENV("BRW_MIL_KILLS")); /* test: as if he had killed so many now */
    if (M.st == M_IDLE) {
        if (M.clock - M.last < MIL_AGAIN || !military_due(M.kt, M.nk, M.clock)) return;
        M.st = M_CALLED, M.t = 60.0f, M.nk = 0;
        LOG("military: called");
    }
    if (M.st == M_CALLED) {
        if ((M.t -= dt) <= 0 || p->cmb->dead_t > 0) { M.st = M_IDLE; return; } /* (no road near him for a minute) */
        if ((M.goal_t -= dt) > 0) return;
        M.goal_t = 0.5f;
        if (!send_tank(p)) return;
        TrafficCar *c = &t->cars[M.ti];
        for (int k = 0; k < MIL_SOLDIERS; k++) M.sol[k] = peds_spawn_soldier(ps, beside(p, c, k), atan2f(-c->fwd.z, c->fwd.x), SOLDIER_HP);
        M.st = M_OUT, M.last = M.clock, M.cool = 2.0f, M.warn_t = 0, M.goal_t = 2.0f, M.lost_t = 0, M.beaten = 0;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, "[TANK] THE MILITARY IS COMING!");
        p->cmb->msg_t = 4.0f;
        LOG("military: a tank and %d soldiers from %.0f %.0f (%.0f away)", soldiers_left(ps), c->pos.x, c->pos.z, v3_dist_xz(c->pos, p->me));
        return;
    }
    int left = soldiers_left(ps), tank = tank_alive(t);
    if (!tank && M.ti >= 0) M.ti = -1;
    if (!tank && !left) {
        if (M.st == M_OUT) {
            snprintf(p->cmb->msg, sizeof p->cmb->msg, "[TANK][STAR] YOU BEAT THE MILITARY!");
            p->cmb->msg_t = 4.0f;
            LOG("military: beaten");
        }
        M.st = M_IDLE;
        goto sound;
    }
    TrafficCar *c = tank ? &t->cars[M.ti] : NULL;
    Vec3 at = c ? c->pos : p->me;
    if (!c) for (int k = 0; k < MIL_SOLDIERS; k++) if (M.sol[k] >= 0) at = ps->p[M.sol[k]].a.pos;
    f32 far = v3_dist_xz(at, p->me);
    if (M.st == M_OUT) {
        M.lost_t = far > MIL_LOSE || (far > 130.0f && !(c && c->goal_on && !c->arrived)) ? M.lost_t + dt : 0.0f;
        if (p->cmb->dead_t > 0 || M.lost_t > 20.0f || (far > MIL_LOSE && M.lost_t > 4.0f)) { /* he is down, or got away: home they go */
            M.st = M_LEAVE, M.t = 40.0f;
            if (c) traffic_goal_off(t, M.ti), c->cruise = 14.0f;
            LOG("military: goes home (%s)", p->cmb->dead_t > 0 ? "he is down" : "he got away");
        }
    }
    if (M.st == M_LEAVE) {
        Vec3 d = v3_sub(at, p->me);
        int seen = d.x * p->cam_fwd.x + d.z * p->cam_fwd.z > 0.2f * far;
        if (far > 260.0f || (far > 110.0f && !seen) || (M.t -= dt) <= 0) { all_over(p); goto sound; }
    }
    if (c) {
        if (M.st == M_OUT && (M.goal_t -= dt) <= 0) { /* he moved: on after him */
            M.goal_t = 1.5f;
            if (v3_dist_xz(M.goal, p->me) > 22.0f && far > TANK_KEEP) {
                int was = c->goal_on;
                if (traffic_goto(t, p->w, M.ti, p->me)) M.goal = p->me;
                else c->goal_on = was;
            }
        }
        gun(p, c, dt);
    }
    for (int k = 0; k < MIL_SOLDIERS; k++) {
        if (M.sol[k] < 0) continue;
        Ped *o = &ps->p[M.sol[k]];
        f32 dh = v3_dist_xz(o->a.pos, p->me);
        int on = M.st == M_OUT && !ps->hero_safe && fabsf(o->a.pos.y - p->me.y) < 25.0f;
        o->hostile = on && (dh < SOLDIER_FIGHT || (o->hostile && dh < SOLDIER_FIGHT * 1.5f) || !c);
        if (o->hostile || o->state != PED_WALK) continue;
        o->goal = c ? beside(p, c, k) : o->a.pos;
        o->goal_yaw = c ? atan2f(-c->fwd.z, c->fwd.x) : o->a.yaw;
        if (c && v3_dist_xz(o->a.pos, o->goal) > 35.0f && dh > 90.0f) o->a.pos = v3_add(o->goal, v3(0, 0.3f, 0)), o->a.vel = v3(0, 0, 0); /* (held up by a wall, far off) */
    }
    if (TESTENV("BRW_LOGMIL") && p->frame % 60 == 0)
        LOG("military: state %d tank %d hp %d at %.0f %.0f v %.1f turret %.2f, %.0f from him, %d soldiers", M.st, M.ti, c ? c->hp : 0, at.x, at.z, c ? c->speed : 0, c ? c->tank_yaw : 0, far, left);
sound: { /* the tank's engine: a low rumble */
        int own = p->pl->in_car && military_is_tank(p->pl->vis), on = !own && tank_alive(t) && p->sfx->engine;
        f32 v = on ? 0.5f * MAX(0.0f, 1.0f - v3_dist_xz(t->cars[M.ti].pos, p->me) / 130.0f) : 0.0f;
        if (v > 0.01f) {
            f32 pt = 0.42f + 0.012f * fabsf(t->cars[M.ti].speed);
            if (M.ch < 0 || !snd_playing(M.ch)) M.ch = snd_play(p->sfx->engine, v, pt, 0, 1);
            snd_set(M.ch, v, pt, play_pan_of(p, t->cars[M.ti].pos));
        } else if (M.ch >= 0) snd_stop(M.ch), M.ch = -1;
    }
}

void military_ball(Play *p, Vec3 at, Vec3 dir) {
    shell(at, dir, 3);
    bang_out(p, at, dir);
}

static void shell_at(Play *p, const TrafficCar *c, Vec3 to, int own) {
    Mat4 m = traffic_matrix(c);
    Vec3 dir, at = muzzle(&m, c->tank_yaw, &dir);
    f32 l = MAX(v3_dist_xz(to, at), 4.0f);
    dir = v3_norm(v3(dir.x, CLAMP((to.y - at.y) / l, -0.6f, 0.45f), dir.z));
    shell(at, dir, own);
    bang_out(p, at, dir);
}
void military_shell(Play *p, const TrafficCar *c, Vec3 to) { shell_at(p, c, to, 2); }
void military_shell_giant(Play *p, const TrafficCar *c, Vec3 to) { shell_at(p, c, to, 4); }

void military_blown(Combat *c, TrafficCar *tc) {
    if (tc->tank != 4 || tc->hero_hit) combat_drop_gold(c, v3_add(tc->pos, v3(5.0f, 0, 0)), MIL_GOLD);
    if (tc->tank > 1) { outbreak_tank_lost(tc); return; }
    LOG("military: the tank blew up at %.0f %.0f", tc->pos.x, tc->pos.z);
    slot_back(tc);
}

void military_hijacked(Peds *ps, Traffic *t, int ti, Vec3 out) {
    if (ti < 0 || ti >= t->n || !t->cars[ti].tank) return;
    M.own_yaw = t->cars[ti].tank_yaw;
    if (t->cars[ti].tank > 1) { outbreak_tank_lost(&t->cars[ti]); return; }
    int s = peds_spawn_soldier(ps, out, 0, SOLDIER_HP); /* its driver: out, and after him with the others */
    for (int k = 0; k < MIL_SOLDIERS && s >= 0; k++) if (M.sol[k] < 0 || !ps->p[M.sol[k]].active) { M.sol[k] = s, s = -1; }
    if (s >= 0) ps->p[s].active = 0; /* (all three still about: they are enough) */
    slot_back(&t->cars[ti]);
    LOG("military: Redbeard took the tank");
}

int military_own_fire(Play *p) {
    if (M.own_cd > 0 || !p->pl->in_car || p->pl->heli || !military_is_tank(p->pl->vis)) return 0;
    M.own_cd = OWN_CD;
    Mat4 m = car_matrix(&p->pl->car);
    Vec3 dir, at = muzzle(&m, M.own_yaw, &dir);
    f32 bd = 1e9f; /* a little aim help: whoever is nearest the gun's own line, within OWN_AIM of it and in plain sight */
    Vec3 flat = dir;
    int got = -1;
    for (int i = 0; i < MAX_PEDS + p->traffic->n; i++) {
        int car = i >= MAX_PEDS;
        const Ped *o = car ? NULL : &p->peds->p[i];
        const TrafficCar *tc = car ? &p->traffic->cars[i - MAX_PEDS] : NULL;
        if (car ? !tc->active : !o->active || o->state == PED_DEAD || o->hp <= 0 || o->pal || o->guide || o->nursery || o->nohurt || peds_loyal(p->peds, i)) continue;
        Vec3 q = v3_sub(v3_add(car ? tc->pos : o->a.pos, v3(0, car ? 2.0f : 1.6f, 0)), at);
        f32 l = sqrtf(q.x * q.x + q.z * q.z) + 1e-3f, fl = sqrtf(flat.x * flat.x + flat.z * flat.z) + 1e-3f;
        if (l < 1.0f || l > OWN_AIM_R || fabsf(q.y) > l * 1.2f + 1.0f) continue;
        f32 off = acosf(CLAMP((q.x * flat.x + q.z * flat.z) / (l * fl), -1.0f, 1.0f)), sc = off * (car ? 1.3f : 1.0f) + l * 0.0025f;
        if (off > OWN_AIM || sc >= bd || world_raycast(p->w, at, v3_add(at, q)) < 0.96f) continue;
        bd = sc, dir = q, got = i;
    }
    dir = v3_norm(dir);
    shell(at, dir, 1);
    bang_out(p, at, dir);
    combat_kick(p->cmb, 0.35f, 0.5f, 0.2f);
    LOG("military: Redbeard fires the tank's gun%s", got < 0 ? "" : got < MAX_PEDS ? " at someone" : " at a car");
    return 1;
}

void military_draw(const Play *p) {
    for (int k = 0; k < NSHELL; k++) {
        if (M.sh[k].t <= 0) continue;
        Vec3 q = M.sh[k].p, d = v3_norm(M.sh[k].v);
        combat_fireball(q, 0.9f);
        atmos_yglow(q, 2.2f, 1.0f, 260.0f);
        atmos_yglow_line(v3_sub(q, v3_scale(d, 4.0f)), q, 0.45f, 0.9f, 260.0f);
    }
    if (M.warn_t > 0 && tank_alive(p->traffic)) {
        Mat4 m = traffic_matrix(&p->traffic->cars[M.ti]);
        Vec3 dir, at = muzzle(&m, p->traffic->cars[M.ti].tank_yaw, &dir);
        atmos_rglow(at, 1.0f + 3.0f * (0.55f - M.warn_t), 1.0f, 260.0f);
    }
}

void military_hud(const Play *p, int sw, int sh, f32 sc) {
    (void)sh;
    if (!tank_alive(p->traffic)) return;
    const TrafficCar *c = &p->traffic->cars[M.ti];
    if (v3_dist_xz(c->pos, p->me) > giga_far(90.0f)) return;
    f32 bw = MIN(sw * 0.3f, 150.0f * sc), bh = 5.0f * sc, x = (sw - bw) * 0.5f, y = 62.0f * sc; /* (under the governor's) */
    f32 k = CLAMP((f32)c->hp / (f32)MIL_HP, 0.0f, 1.0f);
    icon_text_draw("[TANK]", x - 14.0f * sc, y - 2.5f * sc, sc, 0xffffffff);
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, 0x6a8a30ff);
}
