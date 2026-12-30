/* The NOOB - see noob.h */
#include "noob.h"
#include "combat.h"
#include "dragon.h"
#include "fish.h"
#include "speech.h"
#include "traffic.h"
#include "../audio/audio.h"
#include "../platform/platform.h"
#include "../render/render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SEE 28.0f       /* what is this near may take his fancy */
#define STORM_T 3.0f    /* ... for this long at most */
#define PROP_R 5.0f     /* (nothing bigger than this falls to him) */
#define BUMP_PUSH 21.0f /* (20 up: off their feet) */
#define GAS_T 9.0f
#define GAS_R 9.0f
#define SMELL_R 13.0f   /* (it reaches further than one sees) */
#define HOLD_T 12.0f    /* he keeps it in this long at most, for company */
#define NGAS 2
#define KNOCK_T 16.0f  /* people: only so often */
#define CAR_SEE 30.0f
#define CAR_UP 5.0f    /* a car over his head */
#define CARRY 0.5f     /* (his pace under it) */
#define DANCE_T 11.0f
#define FALL_T 0.35f   /* over his own feet: down, */
#define FLAT_T 1.0f    /* flat on his face, */
#define RISE_T 0.5f    /* and up again */
#define SURF_T 13.0f
#define ROOF 4.6f
#define ACT_MAX 16.0f  /* (whatever he is at, given up after this) */
#define FIRST 25.0f     /* the first one after so long, */
#define AGAIN 60.0f     /* the next so long after the last has gone, */
#define LOST 170.0f     /* and one this far off from Redbeard counts as gone after LOST_T */
#define LOST_T 10.0f
#define FAR 150.0f      /* Redbeard further off than this: he only walks */

enum { ACT_NONE, ACT_LIFT, ACT_PULL, ACT_DANCE, ACT_SURF, NACT };
static struct {
    int slot, storm; /* the ped (-1: none about); storm: 1 a person, 2 a prop */
    int who;
    Vec3 goal;
    f32 clock, lost_t;
    f32 storm_t, look_t, near_t, fart_t, talk_t;
    f32 knock_t;
    f32 trip_t; /* until he trips; < 0: so long ago */
    int act, step, car, last; /* what he is up to with the traffic, how far he has got */
    f32 act_t, step_t, all_t, honk_t, way; /* act_t: until the next */
    Vec3 from, to, f0;
    f32 bump[MAX_PEDS];
    struct { Vec3 p; f32 t; } gas[NGAS];
} N = {.slot = -1};

void noob_init(Arena *a, const char *root) {
    memset(&N, 0, sizeof N);
    N.slot = -1, N.clock = TESTENV("BRW_NOOB") ? 0.5f : FIRST;
    (void)a, (void)root;
}

int noob_storming(void) { return N.slot >= 0 && (N.storm || N.act); }

int noob_at(const Peds *ps, Vec3 *p, f32 *yaw) {
    if (N.slot < 0) return 0;
    *p = ps->p[N.slot].a.pos, *yaw = ps->p[N.slot].a.yaw;
    return 1;
}
int noob_busy(void) { return N.slot >= 0 && N.act; }

void noob_pose(Actor *a, f32 t) {
    int carry = N.act == ACT_LIFT && N.step >= 1 && N.step <= 3, dance = N.act == ACT_DANCE && N.step == 1;
    a->cheer = carry ? 1.0f : dance ? 0.0f : noob_storming() ? 0.7f + 0.3f * sinf(t * 15.0f) : 0.0f; /* (arms flailing) */
    f32 d = -N.trip_t; /* (down faster and faster, up slowly) */
    a->flop = N.act || d < 0 ? 0.0f : d < FALL_T ? (d / FALL_T) * (d / FALL_T) : d < FALL_T + FLAT_T ? 1.0f : MAX(0.0f, 1.0f - (d - FALL_T - FLAT_T) / RISE_T);
    if (a->flop > 0) a->cheer = 0.6f; /* (arms out in front) */
    a->dance = dance ? 1 + (int)(t * 0.4f) % 4 : 0;
    if (dance) a->dance_beat = t * 2.3f;
}

int noob_feet(const Peds *ps, int i, Vec3 lane, f32 *mx, f32 *mz) {
    const Actor *a = &ps->p[i].a;
    int storm = N.slot == i && N.storm;
    if (N.slot == i && !N.act && N.trip_t <= -0.5f * FALL_T) { *mx = *mz = 0; return 0; }
    if (N.slot == i && N.act) {
        f32 dx = N.goal.x - a->pos.x, dz = N.goal.z - a->pos.z, l = sqrtf(dx * dx + dz * dz) + 1e-3f;
        int carry = N.act == ACT_LIFT && N.step == 2, go = N.step == 0 || carry;
        f32 k = go ? MIN(1.0f, l) * (carry ? CARRY : 1.0f) / l : 0.0f;
        *mx = dx * k, *mz = dz * k;
        return go && !carry;
    }
    Vec3 to = storm ? N.goal : lane;
    f32 an = atan2f(to.z - a->pos.z, to.x - a->pos.x), t = ps->age, k = storm ? 0.25f : 0.9f;
    an += k * (0.8f * sinf(t * 2.3f) + 0.45f * sinf(t * 5.7f)); /* (never straight) */
    f32 pace = storm ? 1.0f : 0.45f + 0.25f * sinf(t * 1.3f);
    *mx = cosf(an) * pace, *mz = sinf(an) * pace;
    return storm;
}

static f32 heard(const Play *p, Vec3 at) { return CLAMP(1.0f - sqrtf(v3_dist2_xz(at, p->me)) / 60.0f, 0.0f, 1.0f); }

/* mood 0: he is having fun (line 0, his song = 1), 1: cross; line -1: any */
static void say(Play *p, int mood, int line) {
    VoiceSet *v = p->sfx->vo[VG_NOOB][mood];
    Vec3 at = p->peds->p[N.slot].a.pos;
    f32 h = heard(p, at);
    N.talk_t = play_rnd(4.0f, 7.0f);
    if (h > 0.1f && v && speech_free(p->sfx)) speech_say(p->sfx, vb_pick(v, line >= 0 ? (u32)line : (u32)(p->now * 977.0)), 2.6f * h, play_rnd(0.95f, 1.08f), play_pan_of(p, at), N.slot, 0);
}

static int fits(const Play *p, int k) { return N.knock_t <= 0 && k != N.slot && N.bump[k] <= 0 && (peds_calm_walker(p->peds, k) || peds_marcher(p->peds, k)); }

/* something new to storm at: the nearest prop or person he can see, at random which of the two */
static void look(Play *p, const Actor *a) {
    World *w = p->w;
    f32 best = SEE * SEE;
    int prop = play_rnd(0, 1) < 0.8f, got = 0;
    for (int pass = 0; pass < 2 && !got; pass++, prop = !prop) {
        if (prop) {
            for (int b = 0; b < w->nbrk; b++) {
                f32 d = v3_dist2_xz(w->brk[b].p, a->pos);
                if (d > best || w->brk[b].r > PROP_R || fabsf(w->brk[b].p.y - a->pos.y) > 3.0f || w->inst[w->brk[b].inst].hidden) continue;
                best = d, N.goal = w->brk[b].p, got = 2;
            }
        } else {
            for (int k = 0; k < MAX_STREET; k++) {
                f32 d = v3_dist2_xz(p->peds->p[k].a.pos, a->pos);
                if (d > best || !fits(p, k) || fabsf(p->peds->p[k].a.pos.y - a->pos.y) > 3.0f) continue;
                best = d, N.goal = p->peds->p[k].a.pos, N.who = k, got = 1;
            }
        }
    }
    if (!got) return;
    Vec3 e = v3_add(a->pos, v3(0, 2.0f, 0)), g = v3_add(N.goal, v3(0, 2.0f, 0));
    f32 l = v3_dist_xz(e, g), stop = PROP_R + 1.0f; /* (short of it: a prop has walls of its own) */
    if (l > stop && world_raycast(w, e, v3_add(e, v3_scale(v3_sub(g, e), (l - stop) / l))) < 0.98f) return;
    N.storm = got, N.storm_t = STORM_T;
    if (N.talk_t < 2.0f) say(p, 1, -1);
    if (TESTENV("BRW_LOGNOOB")) LOG("noob: storms at a %s %.0f away", got == 2 ? "prop" : "person", l);
}

static void crash(Play *p, const Actor *a, f32 dt) {
    World *w = p->w;
    Peds *ps = p->peds;
    Vec3 f = v3(cosf(a->yaw), 0, -sinf(a->yaw));
    f32 v = heard(p, a->pos);
    if (a->speed < 1.0f && !N.storm) return;
    for (int k = 0; k < MAX_STREET; k++) {
        if (!fits(p, k)) continue;
        Vec3 d = v3_sub(ps->p[k].a.pos, a->pos);
        f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (l > 2.5f || fabsf(d.y) > 3.0f || d.x * f.x + d.z * f.z < 0) continue;
        N.bump[k] = 5.0f, N.storm = 0, N.knock_t = KNOCK_T;
        peds_bump(ps, N.slot, k, v3(d.x / l, 0, d.z / l), BUMP_PUSH);
        if (v > 0 && p->sfx->punch) snd_play(p->sfx->punch, 0.8f * v, 0.8f, play_pan_of(p, a->pos), 0);
        if (TESTENV("BRW_LOGNOOB")) LOG("noob: knocks ped %d over (hp %d)", k, ps->p[k].hp);
    }
    if ((N.near_t -= dt) > 0) return; /* (all the props: ten times a second will do) */
    N.near_t = 0.1f;
    for (int b = 0; b < w->nbrk; b++) {
        Vec3 d = v3_sub(w->brk[b].p, a->pos);
        f32 r = w->brk[b].r + 1.7f;
        if (d.x * d.x + d.z * d.z > r * r || w->brk[b].r > PROP_R || d.y < -4.0f || d.y > 3.0f || !smash_prop(w, b, f, 14.0f)) continue;
        N.storm = 0;
        if (v > 0 && p->sfx->hitenv) snd_play(p->sfx->hitenv, 0.8f * v, 1.2f, play_pan_of(p, a->pos), 0);
        if (TESTENV("BRW_LOGNOOB")) LOG("noob: breaks prop %d", b);
    }
}

static int company(const Play *p, Vec3 at) {
    for (int k = 0; k < MAX_STREET; k++) if (k != N.slot && (peds_calm_walker(p->peds, k) || peds_marcher(p->peds, k)) && p->peds->p[k].imm_t <= 0 && v3_dist2_xz(p->peds->p[k].a.pos, at) < 10.0f * 10.0f) return 1;
    return 0;
}

static void fart(Play *p, const Actor *a) {
    int k = N.gas[0].t > 0;
    if (N.gas[k].t > 0) return;
    N.gas[k].p = v3_add(a->pos, v3(-cosf(a->yaw) * 1.5f, 1.8f, sinf(a->yaw) * 1.5f)), N.gas[k].t = GAS_T;
    f32 v = heard(p, a->pos);
    if (v > 0 && dragon_fart()) snd_play(dragon_fart(), 1.8f * v, play_rnd(0.75f, 1.1f), play_pan_of(p, a->pos), 0);
    if (TESTENV("BRW_LOGNOOB")) LOG("noob: farts at %.1f %.1f", a->pos.x, a->pos.z);
}

/* ---- the traffic ---- */
static void horn(Play *p, Vec3 at, f32 every, f32 dt) {
    if ((N.honk_t -= dt) > 0) return;
    N.honk_t = every * play_rnd(0.7f, 1.3f);
    Sound *s = p->sfx->horn[(int)play_rnd(0, 5.99f)];
    f32 v = heard(p, at);
    if (s && v > 0) snd_play(s, 0.7f * v, play_rnd(0.95f, 1.1f), play_pan_of(p, at), 0);
}
static int may_take(const TrafficCar *c) {
    return c->active && c->on_lane && c->road >= 0 && !c->held && !c->patrol && !c->tank && !c->gov && !c->amb && !c->resc && !c->taxi && !c->driver && !c->shot && !c->goal_on &&
           c->hp > 0 && c->burn_t <= 0 && c->frozen_t <= 0 && c->skid_t <= 0 && c->eaten_t <= 0 && c->bl_t <= 0;
}
static void act_end(Play *p, f32 next) {
    TrafficCar *c = &p->traffic->cars[N.car];
    if (N.act == ACT_LIFT && N.car < p->traffic->n && c->active && c->held) traffic_let_go(p->traffic, p->w, N.car);
    N.act = N.step = 0, N.act_t = next, N.look_t = 1.5f;
}
static int act_find(Play *p, const Actor *a, int act) {
    World *w = p->w;
    f32 best = CAR_SEE * CAR_SEE;
    int got = 0;
    if (act == ACT_DANCE) { /* the middle of the road */
        for (int r = 0; r < w->nlroad; r++) {
            if (r == w->ip_lroad) continue;
            for (int k = w->lroad[r].first + 2; k < w->lroad[r].first + w->lroad[r].n - 2; k++) {
                f32 d = v3_dist2_xz(w->lane[k], a->pos);
                if (d < best && fabsf(w->lane[k].y - a->pos.y) < 3.0f) best = d, N.goal = w->lane[k], got = 1;
            }
        }
    } else for (int k = 0; k < p->traffic->n; k++) {
        const TrafficCar *c = &p->traffic->cars[k];
        f32 d = v3_dist2_xz(c->pos, a->pos);
        if (d > best || !may_take(c) || c->road == w->ip_lroad || fabsf(c->pos.y - a->pos.y) > 3.0f) continue;
        best = d, N.goal = c->pos, N.car = k, got = 1;
    }
    if (!got) return 0;
    Vec3 e = v3_add(a->pos, v3(0, 2.5f, 0)), g = v3_add(N.goal, v3(0, 2.5f, 0));
    return world_raycast(w, e, g) > 0.98f;
}
static void act_step(Play *p, int step) {
    N.step = step, N.step_t = 0;
    if (TESTENV("BRW_LOGNOOB")) LOG("noob: %s, step %d (f%d)", N.act == ACT_LIFT ? "lifts a car" : N.act == ACT_PULL ? "pulls a driver out" : N.act == ACT_SURF ? "surfs on a car" : "dances in the road", step, p->frame);
}
static f32 soft(f32 k) { k = CLAMP(k, 0.0f, 1.0f); return k * k * (3.0f - 2.0f * k); }

static void act_update(Play *p, Ped *pd, f32 dt) {
    Traffic *t = p->traffic;
    Actor *a = &pd->a;
    TrafficCar *c = &t->cars[N.car];
    N.step_t += dt, N.all_t += dt;
    if (N.act != ACT_DANCE && (!c->active || c->hp <= 0 || (N.step > 0 && N.act == ACT_LIFT && !c->held))) { act_end(p, 6.0f); return; }
    if (N.all_t > ACT_MAX) { act_end(p, 6.0f); return; }
    if (N.step == 0) { /* on his way there */
        f32 near = N.act == ACT_DANCE ? 1.5f : 4.8f;
        if (N.act != ACT_DANCE) {
            if (!may_take(c)) { act_end(p, 3.0f); return; }
            N.goal = c->pos, c->stun = MAX(c->stun, 0.4f); /* (the driver sees him coming: brakes) */
        }
        if (N.step_t > 5.0f) { act_end(p, 3.0f); return; }
        if (v3_dist2_xz(a->pos, N.goal) > near * near || (N.act != ACT_DANCE && fabsf(c->speed) > 2.0f)) return;
        if (N.act == ACT_LIFT) {
            traffic_other_side(t, p->w, N.car, &N.to, &N.f0);
            c->held = 1, N.f0 = c->fwd, N.from = c->pos, N.honk_t = 0.3f;
        } else if (N.act == ACT_SURF) {
            c->stun = 0, N.from = a->pos, say(p, 0, 0);
        } else if (N.act == ACT_PULL) {
            Vec3 d = v3_sub(a->pos, c->pos), s = v3_cross(c->fwd, v3(0, 1, 0));
            if (v3_dot(d, s) < 0) s = v3_scale(s, -1.0f);
            int k = peds_yanked_driver(p->peds, c->pos, s, traffic_driver(t, N.car));
            if (k < 0) { act_end(p, 3.0f); return; }
            c->driver = k + 1, c->speed = 0, N.from = v3_add(c->pos, v3_scale(s, 5.2f)), N.f0 = s;
            if (p->sfx->punch) snd_play(p->sfx->punch, 0.8f * heard(p, a->pos), 0.7f, play_pan_of(p, a->pos), 0);
            say(p, 1, 0);
        } else N.honk_t = 1.5f, say(p, 0, 1);
        act_step(p, 1);
        return;
    }
    if (N.act == ACT_PULL) { /* (beside the car, not in it) */
        f32 s = 1.0f - expf(-12.0f * dt);
        a->pos.x += (N.from.x - a->pos.x) * s, a->pos.z += (N.from.z - a->pos.z) * s;
        a->yaw = atan2f(N.f0.z, -N.f0.x);
        if (N.step_t > 1.2f) act_end(p, play_rnd(9.0f, 16.0f));
        return;
    } /* (the driver walks back by himself: drive.c) */
    if (N.act == ACT_DANCE) {
        traffic_make_way(t, a->pos, 0.0f, 24.0f);
        horn(p, a->pos, 1.6f, dt);
        if ((N.talk_t -= dt) <= 0) say(p, 0, 1), N.talk_t = play_rnd(2.5f, 4.0f); /* (his idea of a song) */
        if (N.step_t > DANCE_T) act_end(p, play_rnd(9.0f, 16.0f));
        return;
    }
    if (N.act == ACT_SURF) { /* on the roof, arms out - until he falls off */
        f32 k = MIN(1.0f, N.step_t / 0.5f);
        Vec3 top = v3_add(c->pos, v3_add(v3_scale(c->fwd, c->speed * dt - 0.8f), v3(0, ROOF, 0)));
        if (N.step_t > 0.6f && v3_dist2_xz(a->pos, top) > 12.0f * 12.0f) { act_end(p, 6.0f); return; } /* (the car is somewhere else) */
        a->pos = k < 1.0f ? v3_add(v3_add(v3_scale(N.from, 1.0f - k), v3_scale(top, k)), v3(0, 7.0f * k * (1.0f - k), 0)) : top;
        a->vel = v3(0, 0, 0);
        a->yaw = atan2f(-c->fwd.z, c->fwd.x) + 1.2f + 0.35f * sinf(N.step_t * 2.6f); /* (sideways, as on a board) */
        if ((N.talk_t -= dt) <= 0) say(p, 0, 0);
        if (N.step_t > SURF_T || (N.step_t > 3.0f && v3_dist2_xz(a->pos, p->me) > 80.0f * 80.0f && v3_dist2_xz(c->pos, p->me) > v3_dist2_xz(N.from, p->me))) { /* (while Redbeard can still see it) */
            Vec3 s = v3_cross(c->fwd, v3(0, 1, 0)); /* (to the right: the pavement) */
            int slot = N.slot;
            act_end(p, play_rnd(9.0f, 16.0f));
            a->pos.y += 0.5f;
            peds_bump(p->peds, slot, slot, s, 15.0f);
            if (TESTENV("BRW_LOGNOOB")) LOG("noob: falls off the car (f%d)", p->frame);
        }
        return;
    }
    /* the car over his head */
    Vec3 side = v3_sub(N.to, N.from), at = N.from;
    f32 l = sqrtf(side.x * side.x + side.z * side.z) + 1e-3f, k = 0, up = CAR_UP;
    side = v3(side.x / l, 0, side.z / l);
    traffic_make_way(t, N.to, 14.0f, 34.0f);
    traffic_make_way(t, N.from, 6.0f, 20.0f);
    horn(p, c->pos, 1.1f, dt);
    if (N.step == 1) { /* up */
        f32 s = 1.0f - expf(-9.0f * dt);
        a->pos.x += (N.from.x - a->pos.x) * s, a->pos.z += (N.from.z - a->pos.z) * s;
        a->yaw = atan2f(-side.z, side.x);
        up *= soft(N.step_t / 0.8f);
        N.goal = N.to;
        if (N.step_t > 0.9f) act_step(p, 2);
    } else if (N.step == 2) { /* across */
        at = a->pos, k = CLAMP(v3_dist_xz(a->pos, N.from) / l, 0.0f, 1.0f);
        Vec3 q, qf;
        if (v3_dist2_xz(a->pos, N.to) < 1.0f && traffic_other_side(t, p->w, N.car, &q, &qf)) act_step(p, 3), N.from = v3_sub(N.to, v3_scale(side, l));
    } else { /* down: he steps out from under it, on the far side */
        f32 s = soft(N.step_t / 0.45f) * 5.5f;
        at = N.to, k = 1.0f;
        a->pos.x = N.to.x + side.x * s, a->pos.z = N.to.z + side.z * s;
        up *= 1.0f - soft((N.step_t - 0.2f) / 0.6f);
        if (N.step_t > 0.8f) {
            if (!traffic_put_down(t, p->w, N.car)) { act_end(p, 6.0f); return; }
            if (p->sfx->hitcar) snd_play(p->sfx->hitcar, 0.6f * heard(p, a->pos), 0.8f, play_pan_of(p, a->pos), 0);
            if (TESTENV("BRW_LOGNOOB")) LOG("noob: car %d put down in the other lane (f%d)", N.car, p->frame);
            say(p, 0, 0);
            act_end(p, play_rnd(9.0f, 16.0f));
            return;
        }
    }
    f32 y0 = N.from.y + (N.to.y - N.from.y) * k, an = 3.14159265f * soft(k), cs = cosf(an), sn = sinf(an);
    c->pos = v3(at.x, y0 + up, at.z);
    c->fwd = v3(N.f0.x * cs - N.f0.z * sn, 0, N.f0.x * sn + N.f0.z * cs);
}

static void act_look(Play *p, const Actor *a, f32 dt) {
    if ((N.act_t -= dt) > 0) return;
    N.act_t = 0.5f; /* (nothing about: tries again soon) */
    int want = TESTENV("BRW_NOOBACT") ? atoi(TESTENV("BRW_NOOBACT")) : 1 + (int)play_rnd(0, NACT - 1.01f);
    if (want == N.last && !TESTENV("BRW_NOOBACT")) want = 1 + want % (NACT - 1); /* (not the same twice running) */
    if (want <= ACT_NONE || want >= NACT || !act_find(p, a, want)) return;
    N.act = N.last = want, N.storm = 0, N.all_t = 0;
    act_step(p, 0);
}

void noob_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    for (int g = 0; g < NGAS; g++) {
        if (N.gas[g].t <= 0) continue;
        N.gas[g].t -= dt;
        f32 r = SMELL_R * MIN(1.0f, 0.3f + (GAS_T - N.gas[g].t) * 0.5f);
        for (int k = 0; k < MAX_STREET; k++) {
            const Actor *o = &ps->p[k].a;
            if (k == N.slot || !ps->p[k].active || v3_dist2_xz(o->pos, N.gas[g].p) > r * r || fabsf(o->pos.y - N.gas[g].p.y) > 5.0f) continue;
            if (fish_sicken(ps, k, SICK_TIME) && TESTENV("BRW_LOGNOOB")) LOG("noob: ped %d is sick of it", k);
        }
    }
    int s = -1;
    for (int i = 0; i < MAX_STREET && s < 0; i++) if (ps->p[i].active && ps->p[i].noob && !ps->p[i].zombie && ps->p[i].hp > 0) s = i;
    if (s != N.slot) {
        if (N.act) act_end(p, 5.0f);
        N.slot = s, N.storm = 0, N.act_t = play_rnd(4.0f, 8.0f), N.trip_t = play_rnd(3.0f, 8.0f);
        N.look_t = 2.0f, N.talk_t = 1.0f, N.fart_t = TESTENV("BRW_NOOB") ? 5.0f : play_rnd(6.0f, 14.0f);
        if (s >= 0 && TESTENV("BRW_LOGNOOB")) LOG("noob: ped %d at %.1f %.1f", s, ps->p[s].a.pos.x, ps->p[s].a.pos.z);
    }
    if (s < 0) {
        if ((N.clock -= dt) <= 0) N.clock = 3.0f, peds_spawn_noob(ps, p->w, p->me);
        return;
    }
    N.clock = AGAIN;
    N.lost_t = v3_dist2_xz(ps->p[s].a.pos, p->me) > LOST * LOST ? N.lost_t + dt : 0.0f;
    if (N.lost_t > LOST_T) { if (N.act) act_end(p, 5.0f); ps->p[s].active = 0, N.lost_t = 0, N.clock = 5.0f; return; } /* (missed him: soon another chance) */
    for (int k = 0; k < MAX_PEDS; k++) if (N.bump[k] > 0) N.bump[k] -= dt;
    if (N.knock_t > 0) N.knock_t -= dt;
    Ped *pd = &ps->p[s];
    if (TESTENV("BRW_NOOB") && atoi(TESTENV("BRW_NOOB")) == 2) { /* test: held in front of the camera */
        f32 fx = cosf(p->pl->hero.yaw), fz = -sinf(p->pl->hero.yaw);
        pd->a.pos = v3_add(p->me, v3(fx * 7.0f - fz * 4.0f, 0.1f, fz * 7.0f + fx * 4.0f)), pd->a.yaw = atan2f(fz, -fx) + 0.3f, pd->a.vel = v3(0, 0, 0), pd->wait = 1.0f;
    }
    if (pd->state != PED_WALK || pd->frozen_t > 0 || pd->slimed_t > 0 || pd->flee_t > 0 || v3_dist2_xz(pd->a.pos, p->me) > FAR * FAR) { N.storm = 0; if (N.act) act_end(p, 5.0f); return; }
    if (N.act) { N.fart_t -= dt, act_update(p, pd, dt); return; } /* (he keeps it in while busy) */
    if (N.trip_t < 0 || (!N.storm && pd->a.speed > 1.0f)) { /* walking along: now and then he trips over his own feet */
        f32 was = N.trip_t;
        N.trip_t -= dt;
        if (was >= 0 && N.trip_t < 0 && TESTENV("BRW_LOGNOOB")) LOG("noob: trips (f%d)", p->frame);
        if (was > -FALL_T && N.trip_t <= -FALL_T && p->sfx->punch) snd_play(p->sfx->punch, 0.6f * heard(p, pd->a.pos), 0.6f, play_pan_of(p, pd->a.pos), 0);
        if (was > -FALL_T - FLAT_T && N.trip_t <= -FALL_T - FLAT_T && play_rnd(0, 1) < 0.5f) say(p, 1, 0);
        if (N.trip_t < -FALL_T - FLAT_T - RISE_T) N.trip_t = play_rnd(7.0f, 15.0f);
        if (N.trip_t < 0) { pd->stuck_t = 0; return; }
    }
    act_look(p, &pd->a, dt);
    if (N.storm) {
        if (N.storm == 1) N.goal = ps->p[N.who].a.pos;
        if ((N.storm_t -= dt) <= 0 || (N.storm == 1 && !fits(p, N.who))) N.storm = 0;
    } else if ((N.look_t -= dt) <= 0) N.look_t = play_rnd(1.0f, 2.8f), look(p, &pd->a);
    crash(p, &pd->a, dt);
    if ((N.fart_t -= dt) <= 0 && (N.fart_t < -HOLD_T || company(p, pd->a.pos))) N.fart_t = play_rnd(14.0f, 24.0f), fart(p, &pd->a);
    if ((N.talk_t -= dt) <= 0) {
        N.talk_t = play_rnd(3.5f, 7.0f);
        if (play_rnd(0, 1) < 0.5f) say(p, N.storm != 0, N.storm ? -1 : 0);
    }
}

void noob_draw(const Play *p) {
    for (int g = 0; g < NGAS; g++) {
        f32 t = GAS_T - N.gas[g].t;
        if (N.gas[g].t <= 0 || v3_dist2_xz(N.gas[g].p, p->eye) > 170.0f * 170.0f) continue;
        combat_gas(N.gas[g].p, GAS_R * 0.62f * (1.0f - expf(-1.6f * t)), t, 0.42f * MIN(1.0f, N.gas[g].t / 3.0f));
    }
}
