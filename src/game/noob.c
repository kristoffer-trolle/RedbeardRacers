/* The NOOB - see noob.h */
#include "noob.h"
#include "combat.h"
#include "dragon.h"
#include "fish.h"
#include "speech.h"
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
#define FIRST 25.0f     /* the first one after so long, */
#define AGAIN 60.0f     /* the next so long after the last has gone, */
#define LOST 170.0f     /* and one this far off from Redbeard counts as gone after LOST_T */
#define LOST_T 10.0f
#define FAR 150.0f      /* Redbeard further off than this: he only walks */

static Sound *g_rage;
static struct {
    int slot, storm; /* the ped (-1: none about); storm: 1 a person, 2 a prop */
    int who;
    Vec3 goal;
    f32 clock, lost_t;
    f32 storm_t, look_t, near_t, fart_t, talk_t, rage_t;
    f32 bump[MAX_PEDS];
    struct { Vec3 p; f32 t; } gas[NGAS];
} N = {.slot = -1};

void noob_init(Arena *a, const char *root) {
    memset(&N, 0, sizeof N);
    N.slot = -1, N.clock = TESTENV("BRW_NOOB") ? 0.5f : FIRST;
    g_rage = snd_load(a, root, "sfx/noob_rage.bra");
}

int noob_storming(void) { return N.slot >= 0 && N.storm; }

int noob_feet(const Peds *ps, int i, Vec3 lane, f32 *mx, f32 *mz) {
    const Actor *a = &ps->p[i].a;
    int storm = N.slot == i && N.storm;
    Vec3 to = storm ? N.goal : lane;
    f32 an = atan2f(to.z - a->pos.z, to.x - a->pos.x), t = ps->age, k = storm ? 0.25f : 0.9f;
    an += k * (0.8f * sinf(t * 2.3f) + 0.45f * sinf(t * 5.7f)); /* (never straight) */
    f32 pace = storm ? 1.0f : 0.45f + 0.25f * sinf(t * 1.3f);
    *mx = cosf(an) * pace, *mz = sinf(an) * pace;
    return storm;
}

static f32 heard(const Play *p, Vec3 at) { return CLAMP(1.0f - sqrtf(v3_dist2_xz(at, p->me)) / 60.0f, 0.0f, 1.0f); }

static void rage(Play *p, Vec3 at) {
    f32 v = heard(p, at);
    if (N.rage_t > 0 || v <= 0 || !g_rage) return;
    N.rage_t = 2.0f;
    snd_play(g_rage, 1.1f * v, play_rnd(0.8f, 1.3f), play_pan_of(p, at), 0);
}

static int fits(const Play *p, int k) { return k != N.slot && N.bump[k] <= 0 && (peds_calm_walker(p->peds, k) || peds_marcher(p->peds, k)); }

/* something new to storm at: the nearest prop or person he can see, at random which of the two */
static void look(Play *p, const Actor *a) {
    World *w = p->w;
    f32 best = SEE * SEE;
    int prop = play_rnd(0, 1) < 0.5f, got = 0;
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
    rage(p, a->pos);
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
        N.bump[k] = 5.0f, N.storm = 0;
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
    for (int k = 0; k < MAX_STREET; k++) if (fits(p, k) && p->peds->p[k].imm_t <= 0 && v3_dist2_xz(p->peds->p[k].a.pos, at) < 10.0f * 10.0f) return 1;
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
        N.slot = s, N.storm = 0;
        N.look_t = 2.0f, N.talk_t = 1.0f, N.fart_t = TESTENV("BRW_NOOB") ? 5.0f : play_rnd(6.0f, 14.0f);
        if (s >= 0 && TESTENV("BRW_LOGNOOB")) LOG("noob: ped %d at %.1f %.1f", s, ps->p[s].a.pos.x, ps->p[s].a.pos.z);
    }
    if (s < 0) {
        if ((N.clock -= dt) <= 0) N.clock = 3.0f, peds_spawn_noob(ps, p->w, p->me);
        return;
    }
    N.clock = AGAIN;
    N.lost_t = v3_dist2_xz(ps->p[s].a.pos, p->me) > LOST * LOST ? N.lost_t + dt : 0.0f;
    if (N.lost_t > LOST_T) { ps->p[s].active = 0, N.lost_t = 0, N.clock = 5.0f; return; } /* (missed him: soon another chance) */
    for (int k = 0; k < MAX_PEDS; k++) if (N.bump[k] > 0) N.bump[k] -= dt;
    if (N.rage_t > 0) N.rage_t -= dt;
    Ped *pd = &ps->p[s];
    if (TESTENV("BRW_NOOB") && atoi(TESTENV("BRW_NOOB")) == 2) { /* test: held in front of the camera */
        f32 fx = cosf(p->pl->hero.yaw), fz = -sinf(p->pl->hero.yaw);
        pd->a.pos = v3_add(p->me, v3(fx * 7.0f - fz * 4.0f, 0.1f, fz * 7.0f + fx * 4.0f)), pd->a.yaw = atan2f(fz, -fx) + 0.3f, pd->a.vel = v3(0, 0, 0), pd->wait = 1.0f;
    }
    if (pd->state != PED_WALK || pd->frozen_t > 0 || pd->slimed_t > 0 || pd->flee_t > 0 || v3_dist2_xz(pd->a.pos, p->me) > FAR * FAR) { N.storm = 0; return; }
    if (N.storm) {
        if (N.storm == 1) N.goal = ps->p[N.who].a.pos;
        if ((N.storm_t -= dt) <= 0 || (N.storm == 1 && !fits(p, N.who))) N.storm = 0;
    } else if ((N.look_t -= dt) <= 0) N.look_t = play_rnd(1.0f, 2.8f), look(p, &pd->a);
    crash(p, &pd->a, dt);
    if ((N.fart_t -= dt) <= 0 && (N.fart_t < -HOLD_T || company(p, pd->a.pos))) N.fart_t = play_rnd(14.0f, 24.0f), fart(p, &pd->a);
    if ((N.talk_t -= dt) <= 0) {
        VoiceSet *v = p->sfx->vo[VG_NOOB][N.storm != 0];
        f32 h = heard(p, pd->a.pos);
        N.talk_t = play_rnd(3.5f, 7.0f);
        if (h > 0.25f && v && speech_free(p->sfx) && play_rnd(0, 1) < 0.5f) speech_say(p->sfx, vb_pick(v, (u32)(p->now * 977.0)), 2.6f * h, play_rnd(0.85f, 1.2f), play_pan_of(p, pd->a.pos), s, 0);
        else rage(p, pd->a.pos);
    }
}

void noob_draw(const Play *p) {
    for (int g = 0; g < NGAS; g++) {
        f32 t = GAS_T - N.gas[g].t;
        if (N.gas[g].t <= 0 || v3_dist2_xz(N.gas[g].p, p->eye) > 170.0f * 170.0f) continue;
        combat_gas(N.gas[g].p, GAS_R * 0.62f * (1.0f - expf(-1.6f * t)), t, 0.42f * MIN(1.0f, N.gas[g].t / 3.0f));
    }
}
