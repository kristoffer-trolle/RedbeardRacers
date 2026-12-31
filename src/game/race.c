/* the island race (see race.h): the start, two racers driving the ring road, progress and checkpoints along it, the finish,
 * the gold and the prize-giving on the podium (gen/race.c builds the flag and the podium) */
#include "lang.h"
#include "race.h"
#include "governor.h"
#include "car.h"
#include "carvis.h"
#include "icons.h"
#include "volcano.h"
#include "police.h"
#include "combat.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NCP 6              /* checkpoints between the start and the finish */
#define RACE_TOP 49.0f     /* (car.c MAX_SPEED) */
#define GATE_W 24.0f       /* half the gates' width: the road (ROAD_HW 20) and its edges */
enum { R_OFF, R_COUNT, R_RUN, R_DONE, R_PODIUM };
/* 20-12 (3: a challenge) - dynamite activists walking across the road, police roadblocks (two police cars in a V over
 * the road, a gap in the middle, two officers shooting at everyone in the race). Where: progress along the lap (samples from
 * the flag; the lap is ~648), set up when the race's leader is 20-75 samples from them. */
#define NBOMB 10
#define NBLOCK 3
static const int k_bomb_at[NBOMB] = {55, 100, 140, 240, 275, 335, 400, 455, 520, 590};
static const int k_block_at[NBLOCK] = {122, 300, 490};
typedef struct { int st, slot, grab; } Bomb;            /* st 0 waiting, 1 out (slot), 2 over; grab: he gets a racer too (runs at it) */
typedef struct { int st, cop[2]; Vec3 c, d[2], p[2]; f32 yaw[2]; } Block; /* the two cars: middle p, axis d */

typedef struct { Car c; int vis, idx, fin; f32 done, spin, stuck_t, k, lava_t, blast_cd; } Racer;
static struct {
    int st;
    f32 t, clock;
    int s0, cp_idx[NCP], cp_next;
    f32 cp_done[NCP];
    Racer ai[2];
    int pidx, pfin, nfin, place, order[3]; /* order: who came 1st, 2nd, 3rd (0 = Redbeard, 1/2 = the racers) */
    f32 pdone, out_t, lava_t;
    int pod_ped[2], saved_heli, beep, bot;
    Model *gate, *finish, *medal[3];
    Bomb bomb[NBOMB];
    Block blk[NBLOCK];
    f32 shoot_t[2], hit_cd;
} R;
static Play *g_rp; /* (the test bot: the last update's game) */

/* the checkpoints along the way (world x, z - the ring road's nearest point is taken): the town's west side, its north, the
 * east coast after the volcano, the north-east, by the pirates' base, the south coast */
static const f32 k_cp[NCP][2] = {{-2131.0f, -24.0f}, {-2016.0f, 256.0f}, {-1473.0f, 122.0f}, {-1290.0f, 24.0f}, {-1247.0f, -140.0f}, {-1644.0f, -420.0f}};

static const Vec3 *ring(const World *w, int *n) {
    if (w->nlroad < 1 || !w->lane || !w->lroad[0].loop || w->lroad[0].n < 40) { *n = 0; return NULL; }
    *n = w->lroad[0].n;
    return w->lane + w->lroad[0].first;
}
static int wrapi(int i, int n) { i %= n; return i < 0 ? i + n : i; }
static f32 wrapa(f32 a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
static int nearest(const World *w, Vec3 p) {
    int n, best = 0;
    const Vec3 *rg = ring(w, &n);
    f32 bd = 1e30f;
    for (int i = 0; i < n; i++) { f32 d = v3_dist2_xz(rg[i], p) + (rg[i].y - p.y) * (rg[i].y - p.y) * 4.0f; if (d < bd) bd = d, best = i; }
    return best;
}
/* the way goes DOWN the ring's samples (from the flag: the town, the volcano, the east, the base, the south coast) */
static Vec3 fwd_at(const Vec3 *rg, int n, int i) {
    Vec3 d = v3_sub(rg[wrapi(i - 2, n)], rg[wrapi(i + 2, n)]);
    d.y = 0;
    f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-4f;
    return v3(d.x / l, 0, d.z / l);
}
/* follow along the road: the nearest sample a little back .. a good way ahead (off the road: no progress) */
static void track(const World *w, Vec3 pos, int *idx, f32 *done) {
    int n;
    const Vec3 *rg = ring(w, &n);
    if (!n) return;
    int best = 0, got = 0;
    f32 bd = 48.0f * 48.0f;
    for (int k = -15; k <= 40; k++) {
        Vec3 q = rg[wrapi(*idx - k, n)];
        if (fabsf(q.y - pos.y) > 14.0f) continue;
        f32 d = v3_dist2_xz(q, pos);
        if (d < bd) bd = d, best = k, got = 1;
    }
    if (got) *idx = wrapi(*idx - best, n), *done += (f32)best;
}

void race_init(Arena *a) {
    memset(&R, 0, sizeof R);
    MeshBuilder mb;
    for (int f = 0; f < 2; f++) { /* a gate across the road: two posts, a banner over it (x = along the road, z = across) */
        if (!mb_begin(&mb, a, GATE_W + 4.0f)) continue;
        for (int sd = -1; sd <= 1; sd += 2) {
            mb_box(&mb, v3(-0.5f, -2.0f, sd * GATE_W - 0.5f), v3(0.5f, 10.5f, sd * GATE_W + 0.5f), f ? 0xF4F4F4 : 0xE8E8E8);
            mb_box(&mb, v3(-0.7f, 10.5f, sd * GATE_W - 0.7f), v3(0.7f, 11.2f, sd * GATE_W + 0.7f), f ? 0x141414 : 0xC91A09);
        }
        for (int i = 0; i < 24; i++)
            for (int j = 0; j < 2; j++) {
                f32 z0 = -GATE_W + i * (2.0f * GATE_W / 24.0f), z1 = z0 + 2.0f * GATE_W / 24.0f;
                u32 col = f ? (((i + j) & 1) ? 0x141414 : 0xF4F4F4) : (((i + j) & 1) ? 0xF2CD37 : 0x2a50c0);
                mb_box(&mb, v3(-0.15f, 8.6f + j * 1.0f, z0), v3(0.15f, 9.6f + j * 1.0f, z1), col);
            }
        if (f) R.finish = mb_finish(&mb, "race finish gate"); else R.gate = mb_finish(&mb, "race gate");
    }
    static const u32 mc[3] = {0xF2CD37, 0xC8C8D0, 0xC07A3A};
    for (int k = 0; k < 3; k++) { /* a medal: a disc (eight sides) on a red ribbon, facing +z */
        if (!mb_begin(&mb, a, 2.0f)) continue;
        for (int s = 0; s < 8; s++) {
            f32 a0 = s * 0.7853982f, a1 = a0 + 0.7853982f, r = 0.42f;
            Vec3 c0 = v3(0, 0, 0.06f), p0 = v3(cosf(a0) * r, sinf(a0) * r, 0.06f), p1 = v3(cosf(a1) * r, sinf(a1) * r, 0.06f);
            mb_quad(&mb, c0, p0, p1, p1, mc[k], 1.0f);
            Vec3 b0 = v3(p0.x, p0.y, -0.06f), b1 = v3(p1.x, p1.y, -0.06f);
            mb_quad(&mb, p0, b0, b1, p1, mc[k], 0.75f);
            mb_quad(&mb, v3(0, 0, -0.06f), b1, b0, b0, mc[k], 0.85f); /* (the back) */
        }
        mb_box(&mb, v3(-0.42f, 0.3f, -0.03f), v3(-0.22f, 1.3f, 0.03f), 0xC91A09);
        mb_box(&mb, v3(0.22f, 0.3f, -0.03f), v3(0.42f, 1.3f, 0.03f), 0xC91A09);
        R.medal[k] = mb_finish(&mb, "race medal");
    }
}

int race_running(void) { return R.st != R_OFF; }

static void beep(const Play *p, f32 pitch) { if (p->sfx->confirm) snd_play(p->sfx->confirm, 1.0f, pitch, 0, 0); }
static void say(Play *p, const char *m, f32 t) { snprintf(p->cmb->msg, sizeof p->cmb->msg, "%s", m); p->cmb->msg_t = t; }

static void hazards_clear(Play *p) {
    for (int k = 0; k < NBOMB; k++) {
        Bomb *b = &R.bomb[k];
        if (b->st == 1) {
            Ped *pd = &p->peds->p[b->slot];
            if (pd->active && pd->racebomb && pd->bomber) pd->active = 0;
        }
        b->st = 0;
    }
    for (int k = 0; k < NBLOCK; k++) {
        Block *bl = &R.blk[k];
        if (bl->st == 1)
            for (int e = 0; e < 2; e++) {
                Ped *pd = bl->cop[e] >= 0 ? &p->peds->p[bl->cop[e]] : NULL;
                if (pd && pd->active && pd->cop && pd->state != PED_DEAD) pd->active = 0; /* (they go home: no chase after the race) */
            }
        bl->st = 0;
    }
}

static void stop(Play *p, const char *why) {
    hazards_clear(p);
    for (int k = 0; k < 2; k++)
        if (R.pod_ped[k] >= 0 && R.st == R_PODIUM && p->peds->p[R.pod_ped[k]].active && p->peds->p[R.pod_ped[k]].guide) p->peds->p[R.pod_ped[k]].active = 0;
    if (R.st != R_PODIUM && p->pl->in_car) p->pl->heli = R.saved_heli; /* (his car as it was) */
    if (why) say(p, why, 3.0f);
    LOG("race: over (%s) after %.1f s", why ? why : "prize-giving done", R.clock);
    R.st = R_OFF;
}

static void start(Play *p) {
    const World *w = p->w;
    PlayerState *g = p->pl;
    int n;
    const Vec3 *rg = ring(w, &n);
    if (!n) return;
    /* the racers: two different cars (and so drivers) at random, not his own, not props made cars */
    int cnt = carvis_count(), vis[2] = {-1, -1};
    for (int k = 0; k < 2; k++)
        for (int t = 0; t < 60; t++) {
            int v = (int)play_rnd(0.0f, (f32)cnt - 0.01f);
            const CarVis *cv = carvis_get(v);
            if (!cv || v == g->vis || (k && v == vis[0]) || cv->nroller || cv->has_pre || !strcmp(cv->prefix, "cr") || governor_is_car(v)) continue; /* (nor the governor's / the king's) */
            vis[k] = v;
            break;
        }
    if (vis[0] < 0 || vis[1] < 0) return;
    R.s0 = nearest(w, w->race_flag);
    Vec3 f = fwd_at(rg, n, R.s0), sd = v3(-f.z, 0, f.x);
    /* Redbeard in his car: on foot, the car he came in (parked somewhere) is fetched - else the one he drove last */
    R.saved_heli = g->heli;
    if (!g->in_car) {
        int best = -1;
        f32 bd = 600.0f * 600.0f;
        for (int i = 0; i < g->nparked; i++)
            if (g->parked[i].vis == g->vis && !g->parked[i].burning && g->parked[i].heli <= 1 && v3_dist2_xz(g->parked[i].pos, g->hero.pos) < bd) bd = v3_dist2_xz(g->parked[i].pos, g->hero.pos), best = i;
        if (best >= 0) {
            R.saved_heli = g->parked[best].heli;
            g->paint = g->parked[best].paint, g->nitro = g->parked[best].nitro;
            memcpy(g->plate, g->parked[best].plate, sizeof g->plate);
            g->parked[best] = g->parked[--g->nparked];
        }
        g->in_car = 1;
    }
    g->heli = 0;
    car_spawn(&g->car, w, v3_add(v3_add(rg[R.s0], v3_scale(sd, -4.5f)), v3(0, 1.0f, 0)), f);
    g->car.speed = 0;
    g->cam_snap = 1;
    for (int k = 0; k < 2; k++) {
        Racer *r = &R.ai[k];
        memset(r, 0, sizeof *r);
        r->vis = vis[k];
        r->idx = k ? wrapi(R.s0 + 5, n) : R.s0;
        r->done = k ? -5.0f : 0.0f;
        Vec3 at = k ? rg[r->idx] : v3_add(rg[R.s0], v3_scale(sd, 4.5f));
        car_spawn(&r->c, w, v3_add(at, v3(0, 1.0f, 0)), f);
        const CarVis *cv = carvis_get(r->vis);
        (void)cv; /* (the same car as his: k_speed/k_accel like his - a fair race whatever they drive) */
        const CarVis *mine = carvis_get(g->vis);
        r->c.k_speed = mine ? mine->k_speed : 1.0f, r->c.k_accel = mine ? mine->k_accel : 1.0f;
        r->k = k ? 0.95f : 0.98f; /* (how hard they push: both good, one a little better - 20-12 (2): too easy at 0.92/0.88) */
    }
    for (int k = 0; k < NCP; k++) {
        R.cp_idx[k] = nearest(w, v3(k_cp[k][0], rg[R.s0].y, k_cp[k][1]));
        R.cp_done[k] = (f32)wrapi(R.s0 - R.cp_idx[k], n);
    }
    R.cp_next = 0, R.pidx = R.s0, R.pdone = 0, R.pfin = R.nfin = R.place = 0, R.out_t = 0, R.clock = 0, R.beep = -1;
    R.pod_ped[0] = R.pod_ped[1] = -1;
    memset(R.bomb, 0, sizeof R.bomb), memset(R.blk, 0, sizeof R.blk);
    R.st = R_COUNT, R.t = 0;
    say(p, "[FLAG][CAR] RACE! DRIVE ALL THE WAY ROUND THE ISLAND!", 3.0f);
    LOG("race: start at ring %d of %d (%.0f %.0f) - racers %s and %s, checkpoints at %d %d %d %d %d %d", R.s0, n, rg[R.s0].x, rg[R.s0].z,
        carvis_get(vis[0])->prefix, carvis_get(vis[1])->prefix, R.cp_idx[0], R.cp_idx[1], R.cp_idx[2], R.cp_idx[3], R.cp_idx[4], R.cp_idx[5]);
}

int race_try_start(Play *p) {
    const World *w = p->w;
    if (R.st != R_OFF || !w->race_on || (p->pl->in_car && p->pl->heli >= 2)) return 0; /* (not on the dragon, not in the spaceship) */
    Vec3 me = p->pl->in_car ? p->pl->car.pos : p->pl->hero.pos;
    f32 r = p->pl->in_car ? 14.0f : 9.0f;
    if (v3_dist2_xz(me, w->race_flag) > r * r || fabsf(me.y - w->race_flag.y) > 8.0f) return 0;
    start(p);
    return R.st != R_OFF;
}

const char *race_hint(const Play *p) {
    const World *w = p->w;
    if (R.st != R_OFF || !w->race_on || (p->pl->in_car && p->pl->heli >= 2)) return NULL;
    Vec3 me = p->pl->in_car ? p->pl->car.pos : p->pl->hero.pos;
    f32 r = p->pl->in_car ? 14.0f : 9.0f;
    if (v3_dist2_xz(me, w->race_flag) > r * r || fabsf(me.y - w->race_flag.y) > 8.0f) return NULL;
    return "[FLAG][CAR] PRESS {X}: START THE RACE!";
}

static f32 lead_done(void) { return MAX(R.pdone, MAX(R.ai[0].done, R.ai[1].done)); }

static void hazards_setup(Play *p) {
    const World *w = p->w;
    int n;
    const Vec3 *rg = ring(w, &n);
    f32 lead = lead_done();
    for (int k = 0; k < NBOMB; k++) {
        Bomb *b = &R.bomb[k];
        if (b->st || lead < k_bomb_at[k] - 75 || lead > k_bomb_at[k] - 20) continue;
        int i = wrapi(R.s0 - k_bomb_at[k], n);
        Vec3 f = fwd_at(rg, n, i), s = v3(-f.z, 0, f.x);
        b->slot = peds_spawn_bomber(p->peds, rg[i], atan2f(s.x, s.z), (k & 1) ? 9.0f : -9.0f);
        b->st = b->slot >= 0 ? 1 : 2;
        b->grab = play_rnd(0, 1) < 0.6f;
        if (TESTENV("BRW_LOGRACE")) LOG("race: activist %d out at ring %d (slot %d)", k, i, b->slot);
    }
    for (int k = 0; k < NBLOCK; k++) {
        Block *bl = &R.blk[k];
        if (bl->st || lead < k_block_at[k] - 75 || lead > k_block_at[k] - 20) continue;
        int i = wrapi(R.s0 - k_block_at[k], n);
        Vec3 f = fwd_at(rg, n, i), s = v3(-f.z, 0, f.x);
        bl->c = rg[i];
        for (int e = 0; e < 2; e++) { /* a V, noses in towards the middle and the racers; a gap of ~7 in the middle (a car fits) */
            f32 sg = e ? 1.0f : -1.0f;
            Vec3 d = v3_norm(v3_add(v3_scale(s, -sg * 0.87f), v3_scale(f, -0.5f)));
            bl->d[e] = d;
            bl->p[e] = v3_add(rg[i], v3_scale(s, sg * 7.6f));
            bl->p[e].y = rg[i].y + 0.1f;
            bl->yaw[e] = atan2f(-d.z, d.x);
            Vec3 cp = v3_add(rg[i], v3_add(v3_scale(s, sg * 12.5f), v3_scale(f, 7.0f))); /* (the officers behind the cars) */
            bl->cop[e] = peds_spawn_cop(p->peds, cp, atan2f(f.z, -f.x));
        }
        bl->st = 1;
        if (TESTENV("BRW_LOGRACE")) LOG("race: roadblock %d at ring %d (%.0f %.0f), officers %d %d", k, i, rg[i].x, rg[i].z, bl->cop[0], bl->cop[1]);
    }
}

/* a car against the roadblocks' police cars (two circles each): pushed out, bounced back (1 = hit hard) */
static int block_hit(Car *c) {
    int hard = 0;
    for (int k = 0; k < NBLOCK; k++) {
        const Block *bl = &R.blk[k];
        if (bl->st != 1 || v3_dist2_xz(bl->c, c->pos) > 30.0f * 30.0f) continue;
        for (int e = 0; e < 2; e++)
            for (int q = -1; q <= 1; q += 2) {
                Vec3 o = v3_add(bl->p[e], v3_scale(bl->d[e], q * 1.9f));
                f32 dx = c->pos.x - o.x, dz = c->pos.z - o.z, d = sqrtf(dx * dx + dz * dz), r = 2.1f + 1.7f;
                if (d >= r || d < 1e-3f || fabsf(c->pos.y - o.y) > 4.0f) continue;
                c->pos.x = o.x + dx / d * r, c->pos.z = o.z + dz / d * r;
                if (fabsf(c->speed) > 12.0f) hard = 1;
                c->speed = -c->speed * 0.25f;
            }
    }
    return hard;
}

/* 20-12 (3): a dynamite activist's bang (drive.c, PEV_BOOM) - the racers close by hop and nearly stop */
int race_near(Vec3 c, f32 r) {
    if (R.st != R_RUN && R.st != R_DONE) return 0;
    for (int k = 0; k < 2; k++)
        if (v3_dist2_xz(R.ai[k].c.pos, c) < r * r && fabsf(R.ai[k].c.pos.y - c.y) < 5.0f) return 1;
    return 0;
}
void race_blast(Vec3 c) {
    if (R.st != R_RUN && R.st != R_DONE) return;
    for (int k = 0; k < 2; k++) {
        Car *rc = &R.ai[k].c;
        if (v3_dist2_xz(rc->pos, c) > 9.0f * 9.0f || fabsf(rc->pos.y - c.y) > 6.0f || R.ai[k].blast_cd > 0) continue;
        R.ai[k].blast_cd = 1.0f;
        rc->speed *= 0.15f, rc->vy = 13.0f, rc->on_ground = 0;
        LOG("race: racer %d caught in a blast", k);
    }
}

static void steer_racer(const World *w, const Car *c, int idx, f32 top, f32 lane, CarInput *in) {
    int n;
    const Vec3 *rg = ring(w, &n);
    f32 sp = fabsf(c->speed);
    int ti = wrapi(idx - 4 - (int)(sp * 0.14f), n);
    Vec3 t = rg[ti], tf = fwd_at(rg, n, ti);
    t = v3_add(t, v3_scale(v3(-tf.z, 0, tf.x), lane)); /* (each racer its own line: not nose to tail on the middle one) */
    f32 want = atan2f(-(t.z - c->pos.z), t.x - c->pos.x), diff = wrapa(want - c->yaw);
    int a = 2 + (int)(sp * 0.3f), b = a + 10;
    Vec3 p0 = rg[wrapi(idx - a, n)], p1 = rg[wrapi(idx - b, n)], p2 = rg[wrapi(idx - b - 10, n)];
    f32 bend = fabsf(wrapa(atan2f(-(p2.z - p1.z), p2.x - p1.x) - atan2f(-(p1.z - p0.z), p1.x - p0.x)));
    f32 vmax = top * (1.0f - CLAMP(bend, 0.0f, 1.2f) * 0.45f);
    in->throttle = sp < vmax ? 1.0f : sp > vmax + 6.0f ? -0.6f : 0.15f;
    in->steer = CLAMP(-diff * 2.5f, -1.0f, 1.0f);
    in->brake = 0, in->jump = 0;
}

/* the volcano tunnel's lava falls in the race: not the car's end (a race lost in one go), a hop and nearly stopped - for all three */
static int lava(const Play *p, Car *c, f32 *cool, f32 dt) {
    *cool -= dt;
    if (*cool > 0 || !p->w->nlfall || !volcano_fall_hit(p->w, p->now, c->pos, 2.6f)) return 0;
    *cool = 1.5f;
    c->speed *= 0.15f, c->vy = 9.0f, c->on_ground = 0;
    return 1;
}

static void racer_update(const World *w, Racer *r, f32 rubber, f32 dt) {
    int n;
    const Vec3 *rg = ring(w, &n);
    Car *c = &r->c;
    c->boost = MIN(r->k * rubber, rubber > 1.1f ? 1.04f : 1.0f); /* (catching up: never faster than his car - a clean drive wins - unless far behind) */
    CarInput in;
    f32 lane = r == R.ai ? 4.5f : -4.5f;
    for (int k = 0; k < NBLOCK; k++) /* (a roadblock ahead: through the gap in the middle) */
        if (R.blk[k].st == 1 && v3_dist2_xz(R.blk[k].c, c->pos) < 70.0f * 70.0f) lane = 0;
    steer_racer(w, c, r->idx, RACE_TOP * (c->k_speed > 0 ? c->k_speed : 1.0f) * c->boost, lane, &in);
    car_update(c, w, &in, dt);
    r->spin += c->speed * dt / 1.3f;
    track(w, c->pos, &r->idx, &r->done);
    f32 off = sqrtf(v3_dist2_xz(c->pos, rg[r->idx]));
    if (fabsf(c->speed) < 3.0f || off > 32.0f || c->pos.y < w->sea_level - 1.0f) r->stuck_t += dt;
    else r->stuck_t = 0;
    if (r->stuck_t > 2.5f) { /* stuck, off the road, in the sea: back on the road, going again */
        Vec3 at = rg[wrapi(r->idx - 2, n)];
        car_spawn(c, w, v3_add(at, v3(0, 1.0f, 0)), fwd_at(rg, n, r->idx - 2));
        c->speed = 15.0f;
        r->stuck_t = 0;
        LOG("race: racer %d put back on the road at ring %d", (int)(r - R.ai), r->idx);
    }
}

static void push_apart(Car *a, Car *b, int move_b) {
    f32 dx = a->pos.x - b->pos.x, dz = a->pos.z - b->pos.z, d2 = dx * dx + dz * dz;
    if (d2 > 3.6f * 3.6f || d2 < 1e-4f || fabsf(a->pos.y - b->pos.y) > 3.0f) return;
    f32 d = sqrtf(d2), o = (3.6f - d) * (move_b ? 0.5f : 1.0f);
    a->pos.x += dx / d * o, a->pos.z += dz / d * o;
    if (move_b) b->pos.x -= dx / d * o, b->pos.z -= dz / d * o;
    a->speed *= 0.985f;
}

static void podium(Play *p) {
    const World *w = p->w;
    PlayerState *g = p->pl;
    hazards_clear(p);
    if (g->in_car && g->nparked < MAX_PARKED - 1) { /* his car stays where it stopped */
        g->parked[g->nparked] = (Parked){g->vis, g->car.pos, g->car.yaw, R.saved_heli, 0, g->paint, 0, g->nitro, {0}, 0};
        memcpy(g->parked[g->nparked].plate, g->plate, sizeof g->plate);
        g->nparked++;
    }
    g->in_car = 0, g->heli = 0;
    for (int k = 0; k < 3; k++) {
        int who = R.order[k];
        Vec3 at = w->race_pod[k];
        if (who == 0) {
            g->hero.pos = v3_add(at, v3(0, 0.05f, 0)), g->hero.vel = v3(0, 0, 0), g->hero.yaw = w->race_pod_yaw;
        } else {
            const CarVis *cv = carvis_get(R.ai[who - 1].vis);
            R.pod_ped[who - 1] = peds_spawn_guide(p->peds, cv ? cv->prefix : "bj", v3_add(at, v3(0, 0.05f, 0)), w->race_pod_yaw);
        }
    }
    g->cam_snap = 1;
    R.st = R_PODIUM, R.t = 0;
    LOG("race: prize-giving - 1st %d, 2nd %d, 3rd %d (0 = Redbeard)", R.order[0], R.order[1], R.order[2]);
}

static int rank_now(void) { /* Redbeard's place now */
    int k = 1;
    for (int i = 0; i < 2; i++) if ((R.ai[i].fin && (!R.pfin || R.ai[i].fin < R.pfin)) || (!R.ai[i].fin && !R.pfin && R.ai[i].done > R.pdone)) k++;
    return k;
}

void race_input(Input *in) {
    if (R.st == R_COUNT || R.st == R_PODIUM) {
        in->lx = in->ly = in->gas = in->rev = 0;
        in->held = 0, in->pressed &= BTN_START;
    }
    if (R.bot && (R.st == R_RUN) && g_rp && g_rp->pl->in_car) { /* test: the bot drives Redbeard's car (as the racers do, flat out) */
        CarInput ci;
        const Car *c = &g_rp->pl->car;
        steer_racer(g_rp->w, c, R.pidx, RACE_TOP * (c->k_speed > 0 ? c->k_speed : 1.0f), 0.0f, &ci);
        in->triggers = 0, in->ly = ci.throttle, in->lx = ci.steer;
    }
}

void race_update(Play *p, f32 dt) {
    const World *w = p->w;
    PlayerState *g = p->pl;
    g_rp = p;
    if (TESTENV("BRW_RACE") && p->frame == atoi(TESTENV("BRW_RACE")) && R.st == R_OFF) { /* test: start it from the flag */
        R.bot = TESTENV("BRW_RACE_BOT") != NULL;
        if (!g->in_car) g->hero.pos = v3_add(w->race_flag, v3(2.0f, 0.5f, 0));
        else g->car.pos = v3_add(w->race_flag, v3(2.0f, 1.0f, 0));
        start(p);
    }
    if (R.st == R_OFF) return;
    int n;
    const Vec3 *rg = ring(w, &n);
    if (!n) { R.st = R_OFF; return; }
    (void)rg;
    R.t += dt;
    if (p->cmb->dead_t > 0 && R.st != R_PODIUM) { stop(p, "[X][FLAG] THE RACE IS OVER"); return; }
    if (R.st == R_COUNT) { /* 3 2 1: everyone waits */
        g->car.speed = 0;
        int k = (int)R.t;
        if (k != R.beep && k < 3) R.beep = k, beep(p, 1.0f);
        if (R.t >= 3.0f) {
            R.st = R_RUN, R.t = 0;
            beep(p, 1.7f);
            if (p->sfx->horn[0]) snd_play(p->sfx->horn[0], 0.8f, 1.0f, 0, 0);
        }
        return;
    }
    if (R.st == R_PODIUM) {
        f32 cheer = 0.6f + 0.4f * sinf(R.t * 6.0f);
        for (int k = 0; k < 3; k++) {
            int who = R.order[k];
            Vec3 at = w->race_pod[k];
            if (who == 0) { g->hero.pos.x = at.x, g->hero.pos.z = at.z, g->hero.yaw = w->race_pod_yaw, g->hero.cheer = k == 0 ? cheer : 0; continue; }
            int s = R.pod_ped[who - 1];
            if (s < 0 || !p->peds->p[s].active) continue;
            Actor *a = &p->peds->p[s].a;
            a->pos = v3_add(at, v3(0, 0.05f, 0)), a->vel = v3(0, 0, 0), a->yaw = w->race_pod_yaw, a->speed = 0;
            a->cheer = k == 0 ? cheer : 0;
        }
        if (R.t > 7.0f) { g->hero.cheer = 0; stop(p, NULL); }
        return;
    }
    R.clock += dt;
    if (R.bot) p->cmb->car_hp = p->cmb->car_max, p->cmb->hp = combat_max_hp(p->cmb); /* (test: the bot is only timing the course) */
    /* Redbeard's progress along the road, the gates */
    Vec3 me = g->in_car ? g->car.pos : g->hero.pos;
    if (!R.pfin) track(w, me, &R.pidx, &R.pdone);
    if (g->in_car && lava(p, &g->car, &R.lava_t, dt)) {
        say(p, "[FIRE][CAR] LAVA!", 1.5f);
        if (p->sfx->lava) snd_play(p->sfx->lava, 1.0f, 1.0f, 0, 0);
        if (TESTENV("BRW_LOGRACE")) LOG("race: Redbeard in a lava fall at %.1f s", R.clock);
    }
    R.out_t = g->in_car ? 0.0f : R.out_t + dt;
    if (R.out_t > 8.0f && !R.pfin) { stop(p, "[X][FLAG] THE RACE IS OVER - YOU GOT OUT"); return; }
    while (R.cp_next < NCP && R.pdone >= R.cp_done[R.cp_next]) {
        R.cp_next++;
        char m[160];
        snprintf(m, sizeof m, T("[FLAG][OK] CHECKPOINT %d / %d"), R.cp_next, NCP);
        say(p, m, 1.6f);
        beep(p, 1.35f);
        if (TESTENV("BRW_LOGRACE")) LOG("race: checkpoint %d at %.1f s (place %d)", R.cp_next, R.clock, rank_now());
    }
    /* the racers */
    for (int k = 0; k < 2; k++) {
        Racer *r = &R.ai[k];
        if (r->fin && r->done > n + 40) { r->c.speed *= 1.0f - MIN(1.0f, dt * 1.5f); continue; } /* (past the line: slowing down) */
        f32 lead = r->done - R.pdone;
        f32 rubber = R.pfin ? 1.0f : lead > 80.0f ? 0.86f : lead > 30.0f ? 0.94f : lead < -80.0f ? 1.12f : lead < -30.0f ? 1.05f : 1.0f; /* (they keep close) */
        if (lava(p, &r->c, &r->lava_t, dt) && TESTENV("BRW_LOGRACE")) LOG("race: racer %d in a lava fall at %.1f s", k, R.clock);
        racer_update(w, r, rubber, dt);
        if (!r->fin && r->done >= (f32)n) {
            r->fin = ++R.nfin;
            R.order[r->fin - 1] = 1 + k;
            LOG("race: racer %d (%s) finishes %d. after %.1f s", k, carvis_get(r->vis)->prefix, r->fin, R.clock);
        }
    }
    hazards_setup(p);
    R.hit_cd -= dt;
    if (g->in_car && block_hit(&g->car) && R.hit_cd <= 0) { /* (into a police car) */
        R.hit_cd = 0.6f;
        p->cmb->car_hp -= p->cmb->car_max * 0.12f;
        p->cmb->car_hurt_t = 0.3f;
        if (p->sfx->hitcar) snd_play(p->sfx->hitcar, 1.0f, 0.9f, 0, 0);
    }
    for (int k = 0; k < 2; k++) {
        Racer *r = &R.ai[k];
        block_hit(&r->c);
        for (int b = 0; b < NBOMB; b++) { /* driving into an activist: BOOM */
            if (R.bomb[b].st != 1) continue;
            const Ped *pd = &p->peds->p[R.bomb[b].slot];
            if (!pd->active || !pd->racebomb || !pd->bomber) { if (TESTENV("BRW_LOGRACE")) LOG("race: activist %d gone (active %d racebomb %d bomber %d state %d) at %.1f s", b, pd->active, pd->racebomb, pd->bomber, pd->state, R.clock); R.bomb[b].st = 2; continue; }
            if (TESTENV("BRW_LOGRACE") && v3_dist2_xz(pd->a.pos, r->c.pos) < 15.0f * 15.0f && p->frame % 6 == 0) LOG("race: racer %d %.1f from activist %d (bomber %d, y %.1f/%.1f)", k, sqrtf(v3_dist2_xz(pd->a.pos, r->c.pos)), b, pd->bomber, pd->a.pos.y, r->c.pos.y);
            f32 rr = R.bomb[b].grab ? 7.0f : 3.2f; /* (the ones that "get" a racer jump at it - fair: not only Redbeard meets them) */
            if (v3_dist2_xz(pd->a.pos, r->c.pos) < rr * rr && fabsf(pd->a.pos.y - r->c.pos.y) < 4.0f) {
                Vec3 at = pd->a.pos;
                peds_bomber_blow(p->peds, R.bomb[b].slot);
                race_blast(at); /* (here: the game's bang handling may be far off-screen) */
            }
        }
        R.shoot_t[k] -= dt, r->blast_cd -= dt;
        for (int b = 0; b < NBLOCK; b++) { /* the officers shoot at the racers going by */
            const Block *bl = &R.blk[b];
            if (bl->st != 1 || v3_dist2_xz(bl->c, r->c.pos) > 45.0f * 45.0f || R.shoot_t[k] > 0) continue;
            int alive = 0;
            for (int e = 0; e < 2; e++) alive += bl->cop[e] >= 0 && p->peds->p[bl->cop[e]].active && p->peds->p[bl->cop[e]].cop && p->peds->p[bl->cop[e]].hp > 0;
            if (!alive) continue;
            R.shoot_t[k] = 0.45f;
            f32 hd = sqrtf(v3_dist2_xz(r->c.pos, me));
            if (p->sfx->shot && hd < 90.0f) snd_play(p->sfx->shot, 0.6f * (1.0f - hd / 90.0f), 1.1f, 0, 0);
            if (play_rnd(0, 1) < 0.35f * alive) r->c.speed *= 0.8f; /* (hit: it wobbles, loses speed) */
        }
    }
    push_apart(&R.ai[0].c, &R.ai[1].c, 1);
    if (g->in_car) for (int k = 0; k < 2; k++) push_apart(&g->car, &R.ai[k].c, 1);
    if (TESTENV("BRW_LOGRACE") && (int)(R.clock / 5.0f) != (int)((R.clock - dt) / 5.0f))
        LOG("race: %.0f s - Redbeard %.0f (%.0f %.1f %.0f, speed %.0f, ring %d, ks %.2f bm %.2f pad %.2f hp %.0f stuck %.1f), racers %.0f %.0f, place %d", R.clock, R.pdone, me.x, me.y, me.z, g->car.speed,
            R.pidx, g->car.k_speed, g->car.boost, g->car.pad_mul, p->cmb->car_hp, g->car.stuck_t, R.ai[0].done, R.ai[1].done, rank_now());
    int late = !R.pfin && R.st == R_RUN && R.ai[0].fin && R.ai[1].fin; /* both the others are home: he is third, the race is over */
    if (late) LOG("race: both the others are home - Redbeard is third after %.1f s", R.clock);
    if (late || (!R.pfin && R.pdone >= (f32)n && R.cp_next >= NCP)) { /* over the line */
        R.pfin = ++R.nfin;
        R.order[R.pfin - 1] = 0;
        R.place = R.pfin;
        int gold = R.place == 1 ? RACE_GOLD1 : R.place == 2 ? RACE_GOLD2 : RACE_GOLD3;
        p->cmb->gold += gold;
        char m[160];
        snprintf(m, sizeof m, T("[FLAG][STAR] NO. %d! [GOLD] +%d GOLD"), R.place, gold);
        say(p, m, 4.0f);
        if (R.place == 1) p->sfx->hurra_t = 3.0f;
        if (p->sfx->coin) snd_play(p->sfx->coin, 1.0f, 1.0f, 0, 0);
        LOG("race: Redbeard finishes %d. after %.1f s (+%d gold)", R.place, R.clock, gold);
        R.st = R_DONE, R.t = 0;
    }
    if (R.st == R_DONE && R.t > 2.5f) {
        int k = R.nfin; /* the rest by how far they got */
        int a = R.ai[0].fin ? -1 : 0, b = R.ai[1].fin ? -1 : 1;
        if (a >= 0 && b >= 0 && R.ai[1].done > R.ai[0].done) { int t = a; a = b; b = t; }
        if (a >= 0 && k < 3) R.order[k++] = 1 + a;
        if (b >= 0 && k < 3) R.order[k++] = 1 + b;
        podium(p);
        return;
    }
    if (R.clock > 300.0f) stop(p, "[X][FLAG] THE RACE IS OVER");
}

int race_camera(Vec3 *eye, Vec3 *target) {
    if (R.st != R_PODIUM || !g_rp) return 0;
    const World *w = g_rp->w;
    Vec3 c = w->race_pod[0], f = v3(cosf(w->race_pod_yaw), 0, -sinf(w->race_pod_yaw)), s = v3(-f.z, 0, f.x);
    f32 sw = 2.5f * sinf(R.t * 0.5f);
    *eye = v3_add(v3_add(c, v3_scale(f, 13.0f)), v3_add(v3_scale(s, sw), v3(0, 3.0f, 0)));
    *target = v3_add(c, v3(0, 0.6f, 0));
    return 1;
}

void race_draw(const Play *p) {
    const World *w = p->w;
    int n;
    const Vec3 *rg = ring(w, &n);
    if (!n || !w->race_on) return;
    if (R.st == R_OFF) { /* 20-12 (2): seen from afar - the start/finish gate over the road, a big arrow over the flag */
        if (v3_dist2_xz(p->eye, w->race_flag) > 600.0f * 600.0f) return;
        static int s0 = -1;
        if (s0 < 0) s0 = nearest(w, w->race_flag);
        Vec3 c = rg[s0], f = fwd_at(rg, n, s0), s = v3_cross(f, v3(0, 1, 0));
        Mat4 m = {{f.x, 0, f.z, 0, 0, 1, 0, 0, s.x, 0, s.z, 0, c.x, c.y, c.z, 1}};
        if (R.finish) r_draw_model(R.finish, &m);
        combat_marker_big(v3_add(w->race_flag, v3(0, 6.0f, 0)), (f32)p->now, 3.0f);
        return;
    }
    if (R.st != R_PODIUM) {
        for (int k = 0; k < 2; k++) { /* the racers' cars */
            const Racer *r = &R.ai[k];
            if (v3_dist2_xz(r->c.pos, p->eye) > 700.0f * 700.0f) continue;
            const CarVis *cv = carvis_get(r->vis);
            if (!cv) continue;
            Mat4 m = car_matrix(&r->c);
            carvis_spin(r->spin);
            carvis_draw(cv, &m, 1);
        }
        const CarVis *pv = police_vis() >= 0 ? carvis_get(police_vis()) : NULL;
        for (int k = 0; k < NBLOCK && pv; k++) /* the roadblocks' police cars */
            for (int e = 0; R.blk[k].st == 1 && e < 2; e++) {
                if (v3_dist2_xz(R.blk[k].c, p->eye) > 700.0f * 700.0f) continue;
                Car tc;
                memset(&tc, 0, sizeof tc);
                tc.pos = R.blk[k].p[e], tc.yaw = R.blk[k].yaw[e], tc.up = v3(0, 1, 0);
                Mat4 m = car_matrix(&tc);
                carvis_spin(0);
                carvis_draw(pv, &m, 1);
            }
        for (int k = R.cp_next; k <= NCP; k++) { /* the gates still to come (and the finish) */
            int i = k < NCP ? R.cp_idx[k] : R.s0;
            Vec3 c = rg[i], f = fwd_at(rg, n, i), s = v3_cross(f, v3(0, 1, 0));
            if (v3_dist2_xz(c, p->eye) > 800.0f * 800.0f) continue;
            Mat4 m = {{f.x, 0, f.z, 0, 0, 1, 0, 0, s.x, 0, s.z, 0, c.x, c.y, c.z, 1}};
            const Model *gm = k < NCP ? R.gate : R.finish;
            if (gm) r_draw_model(gm, &m);
            if (k == R.cp_next) combat_marker(v3_add(c, v3(0, 5.0f, 0)), (f32)p->now); /* (the next one: the yellow arrow) */
        }
        return;
    }
    for (int k = 0; k < 3; k++) { /* the medals on their chests */
        if (!R.medal[k]) continue;
        Vec3 at = w->race_pod[k], f = v3(cosf(w->race_pod_yaw), 0, -sinf(w->race_pod_yaw)), s = v3_cross(v3(0, 1, 0), f);
        Vec3 c = v3_add(v3_add(at, v3(0, 2.55f, 0)), v3_scale(f, 0.75f));
        Mat4 m = {{s.x, 0, s.z, 0, 0, 1, 0, 0, f.x, 0, f.z, 0, c.x, c.y, c.z, 1}};
        r_draw_model(R.medal[k], &m);
    }
}

void race_hud(const Play *p, int sw, int sh, f32 sc) {
    (void)p;
    char buf[64];
    if (R.st == R_COUNT || (R.st == R_RUN && R.t < 1.0f)) { /* 3 2 1 GO! - big in the middle */
        int k = 3 - (int)R.t;
        if (R.st == R_RUN) snprintf(buf, sizeof buf, "GO!");
        else snprintf(buf, sizeof buf, "%d", k);
        f32 frac = R.st == R_RUN ? R.t : R.t - (f32)(int)R.t;
        f32 s = sc * (6.0f + 2.0f * (1.0f - frac)), tw = icon_text_width(buf, s);
        u32 col = R.st == R_RUN ? 0x40E040ffu : k == 1 ? 0xF2CD37ffu : 0xff5040ffu;
        icon_text_draw(buf, (sw - tw) * 0.5f, sh * 0.42f, s, col);
    }
    if (R.st == R_RUN || R.st == R_COUNT || R.st == R_DONE) {
        int pl = R.pfin ? R.place : rank_now();
        snprintf(buf, sizeof buf, "[FLAG] %d / 3   [STAR] %d / %d", pl, R.cp_next, NCP);
        f32 s = sc * 1.8f, tw = icon_text_width(buf, s);
        r_quad2d((sw - tw) * 0.5f - 5 * sc, sh * 0.13f - 3 * sc, tw + 10 * sc, 10 * s + 6 * sc, 0, 0, 0, 0, 0, 0x60);
        icon_text_draw(buf, (sw - tw) * 0.5f, sh * 0.13f, s, 0xffffffffu);
    }
    if (R.st == R_PODIUM && R.place) {
        snprintf(buf, sizeof buf, T("[STAR] NO. %d   [GOLD] +%d"), R.place, R.place == 1 ? RACE_GOLD1 : R.place == 2 ? RACE_GOLD2 : RACE_GOLD3);
        f32 s = sc * (2.6f + 0.2f * sinf(R.t * 6.0f)), tw = icon_text_width(buf, s);
        icon_text_draw(buf, (sw - tw) * 0.5f, sh * 0.16f, s, 0xF2CD37ffu);
    }
}
