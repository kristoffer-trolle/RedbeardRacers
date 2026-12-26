/* 19-12: speed boost pads (see boostpad.h) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boostpad.h"
#include "boostpad_tex.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"

#define MAX_PAD 24 /* (in pairs: one in each lane, its arrows the way that lane drives) */
#define PAD_HL 10.0f     /* half its length (along the road) */
#define PAD_TINT 0xc4c0b8 /* 19-12: dimmer, like the road's baked light - it stood out too much */
#define PAD_HW 4.6f      /* half its width (the lane is 13) */
#define PAD_LIFT 0.6f    /* over the ground (the road is drawn ~0.4 over its collision; no flicker far off) */
#define PAD_GAP 260.0f   /* at least this far from the next one */
#define BOOST_T 3.0f     /* seconds of more speed */
#define BOOST_FADE 1.0f  /* the last second: back to normal (the top speed sinks, it doesn't snap) */
#define BOOST_HERO 1.7f  /* Redbeard: more than the others */
#define NPC_CH 3

static struct {
    int n;
    Vec3 c[MAX_PAD], f[MAX_PAD]; /* centre (on the road), forward = the chevrons' direction */
    Model *m;
    Vec3 org;
    f32 t;                       /* Redbeard's boost left */
    int ch;                      /* his roar */
    int npc_ch[NPC_CH];
    f32 npc_ch_t[NPC_CH];
    int was_on;                  /* (his car was on a pad last frame: one kick per pass) */
} B;

/* the player's drawing: gold, black edge, four red chevrons with a dark rim pointing forward (v up the texture) */
/* 19-12: the art is a polished version of a hand drawing (tools/art/boostpad.png -> tools/dev/boostpad_tex.py),
 * 32x64, row 0 = the back of the pad, the arrows point to the front */
static u32 pad_texture(void) {
    enum { W = BOOSTPAD_TEX_W, H = BOOSTPAD_TEX_H };
    static u8 px[W * H * 4];
    for (int k = 0; k < W * H; k++)
        px[k * 4] = k_boostpad_rgb[k * 3], px[k * 4 + 1] = k_boostpad_rgb[k * 3 + 1], px[k * 4 + 2] = k_boostpad_rgb[k * 3 + 2], px[k * 4 + 3] = 255;
    return r_texture_create_rgba(W, H, px);
}

/* how straight and open the road is round lane sample i of road r: 0 = no good, else the length that is straight */
static f32 spot_score(const World *w, int r, int i) {
    int f0 = w->lroad[r].first, n = w->lroad[r].n;
    if (i < 3 || i > n - 4) return 0;
    Vec3 p = w->lane[f0 + i];
    Vec3 d0 = v3_sub(w->lane[f0 + i + 1], w->lane[f0 + i - 1]);
    d0.y = 0;
    if (v3_len(d0) < 0.1f) return 0;
    d0 = v3_norm(d0);
    f32 len = 0;
    for (int sd = -1; sd <= 1; sd += 2) { /* out both ways while it stays straight and flat (up to 70) */
        f32 run = 0;
        for (int k = i; k + sd >= 0 && k + sd < n; k += sd) {
            Vec3 a = w->lane[f0 + k], b = w->lane[f0 + k + sd], e = v3_sub(b, a);
            f32 el = sqrtf(e.x * e.x + e.z * e.z);
            if (el < 0.01f) continue;
            if (fabsf(e.x * d0.x + e.z * d0.z) / el < 0.995f) break; /* (bends more than ~6 degrees) */
            if (fabsf(b.y - p.y) > 4.0f) break;
            run += el;
            if (run > 70.0f) break;
        }
        if (run < 40.0f) return 0;
        len += run;
    }
    /* no other road near (junctions), not in a tunnel / under a bridge, few houses round it */
    for (int r2 = 0; r2 < w->nlroad; r2++)
        for (int k = 0; k < w->lroad[r2].n; k += 2) {
            if (r2 == r && k > i - 40 && k < i + 40) continue;
            Vec3 q = w->lane[w->lroad[r2].first + k];
            if (fabsf(q.x - p.x) < 45.0f && fabsf(q.z - p.z) < 45.0f && fabsf(q.y - p.y) < 30.0f) return 0;
        }
    if (world_raycast(w, v3_add(p, v3(0, 2.0f, 0)), v3_add(p, v3(0, 40.0f, 0))) < 0.999f) return 0;
    int houses = 0;
    for (int k = 0; k < w->ninst; k++) {
        const WorldInst *in = &w->inst[k];
        if (in->radius < 7.0f || in->radius > 80.0f) continue;
        f32 dx = in->pos.x - p.x, dz = in->pos.z - p.z;
        if (dx * dx + dz * dz < 40.0f * 40.0f) houses++;
    }
    if (houses > 3) return 0;
    return len - 8.0f * (f32)houses;
}

static int far_from_pads(Vec3 p) {
    for (int k = 0; k < B.n; k++) {
        f32 dx = B.c[k].x - p.x, dz = B.c[k].z - p.z;
        if (dx * dx + dz * dz < PAD_GAP * PAD_GAP) return 0;
    }
    return 1;
}

static void add_pad(const World *w, int r, int i, int dir) {
    if (B.n >= MAX_PAD) return;
    int f0 = w->lroad[r].first;
    Vec3 p = w->lane[f0 + i], d = v3_sub(w->lane[f0 + i + 1], w->lane[f0 + i - 1]);
    d.y = 0;
    d = v3_scale(v3_norm(d), (f32)dir);
    Vec3 right = v3(-d.z, 0, d.x); /* right-hand traffic: the middle of the right lane (traffic.c: 6.5) */
    B.c[B.n] = v3_add(p, v3_scale(right, 6.5f));
    B.f[B.n] = d;
    B.n++;
}
/* 19-12: a pad only boosts the way its arrows point - so one in each lane, each pointing the way that lane drives */
static void add_pair(const World *w, int r, int i) {
    if (B.n + 2 > MAX_PAD) return;
    add_pad(w, r, i, 1);
    add_pad(w, r, i, -1);
}

void boostpad_init(Arena *a, const World *w) {
    memset(&B, 0, sizeof B);
    B.ch = -1;
    for (int k = 0; k < NPC_CH; k++) B.npc_ch[k] = -1;
    if (!w->lane || w->nlroad <= 0) return;
    /* the player's two spots in Pirathavnen first (19-12: (-1529, -53) and (-1427, -329)), then the best open straights */
    static const f32 want[][2] = {{-1529.0f, -53.0f}, {-1427.0f, -329.0f}};
    for (int s = 0; s < 2; s++) {
        int br = -1, bi = -1;
        f32 bd = 30.0f * 30.0f;
        for (int r = 0; r < w->nlroad; r++) {
            if (r == w->ip_lroad) continue;
            for (int i = 2; i < w->lroad[r].n - 2; i++) {
                Vec3 q = w->lane[w->lroad[r].first + i];
                f32 d = (q.x - want[s][0]) * (q.x - want[s][0]) + (q.z - want[s][1]) * (q.z - want[s][1]);
                if (d < bd) bd = d, br = r, bi = i;
            }
        }
        if (br >= 0) add_pair(w, br, bi);
    }
    for (int round = 0; round < 10 && B.n < MAX_PAD; round++) {
        int br = -1, bi = -1;
        f32 best = 0;
        for (int r = 0; r < w->nlroad; r++) {
            if (r == w->ip_lroad) continue;
            for (int i = 3; i < w->lroad[r].n - 3; i += 2) {
                if (!far_from_pads(w->lane[w->lroad[r].first + i])) continue;
                f32 sc = spot_score(w, r, i);
                if (sc > best) best = sc, br = r, bi = i;
            }
        }
        if (br < 0) break;
        add_pair(w, br, bi);
    }
    /* the model: every pad as a strip that follows the road (4 pieces along), relative to the island's middle */
    B.org = v3(-1640.0f, 0, 0);
    f32 ext = 10.0f;
    for (int k = 0; k < B.n; k++) ext = MAX(ext, MAX(fabsf(B.c[k].x - B.org.x), MAX(fabsf(B.c[k].y), fabsf(B.c[k].z - B.org.z))) + 12.0f);
    u32 tex = pad_texture();
    MeshBuilder mb;
    if (!B.n || !tex || !mb_begin(&mb, a, ext)) { B.n = 0; return; }
    mb_texture(&mb, tex);
    for (int k = 0; k < B.n; k++) {
        Vec3 f = B.f[k], rt = v3(-f.z, 0, f.x);
        /* 19-12 (it went down into the road in places): a finer grid (8 along, 3 across - the road is crowned and curves),
         * each point the highest ground in a little circle round it (the drawn road is not quite its collision) */
        enum { NA = 8, NC = 2 };
        Vec3 g[NA + 1][NC + 1];
        for (int j = 0; j <= NA; j++)
            for (int sd = 0; sd <= NC; sd++) {
                Vec3 q = v3_add(B.c[k], v3_add(v3_scale(f, -PAD_HL + 2.0f * PAD_HL * (f32)j / NA), v3_scale(rt, PAD_HW * (2.0f * sd / NC - 1.0f))));
                f32 y = -1e9f;
                for (int s = 0; s < 5; s++) {
                    static const f32 o[5][2] = {{0, 0}, {1.2f, 0}, {-1.2f, 0}, {0, 1.2f}, {0, -1.2f}};
                    GroundHit gh;
                    if (world_ground(w, q.x + o[s][0], q.z + o[s][1], B.c[k].y + 3.0f, &gh)) y = MAX(y, gh.y);
                }
                q.y = y > -1e8f ? y : B.c[k].y;
                g[j][sd] = v3_sub(v3_add(q, v3(0, PAD_LIFT + (TESTENV("BRW_PADLIFT") ? (f32)atof(TESTENV("BRW_PADLIFT")) : 0.0f), 0)), B.org);
            }
        for (int j = 0; j < NA; j++)
            for (int c = 0; c < NC; c++) { /* (mb_quad_uv: v runs p0 -> p1, u p1 -> p2: along, then across - turned so it faces up) */
                Vec3 lb = g[j][c], lf = g[j + 1][c], rf = g[j + 1][c + 1], rb = g[j][c + 1];
                f32 v0 = (f32)j / NA, v1 = (f32)(j + 1) / NA, u0 = (f32)c / NC, u1 = (f32)(c + 1) / NC;
                Vec3 nrm = v3_cross(v3_sub(lf, lb), v3_sub(rf, lb));
                if (nrm.y > 0) mb_quad_uv(&mb, lb, lf, rf, rb, u0, v0, u1, v1, PAD_TINT, 1.0f);
                else mb_quad_uv(&mb, rb, rf, lf, lb, u1, v0, u0, v1, PAD_TINT, 1.0f);
            }
    }
    B.m = mb_finish(&mb, "boost pads");
    for (int k = 0; k < B.n; k++)
        LOG("boost pad %d at %.0f %.1f %.0f towards %.2f %.2f", k, B.c[k].x, B.c[k].y, B.c[k].z, B.f[k].x, B.f[k].z);
}

/* is q on pad k (the car's middle, a little either side), going (fwd) the way its arrows point */
static int on_pad(int k, Vec3 q, Vec3 fwd) {
    if (fwd.x * B.f[k].x + fwd.z * B.f[k].z < 0.5f) return 0;
    Vec3 d = v3_sub(q, B.c[k]);
    f32 along = d.x * B.f[k].x + d.z * B.f[k].z, across = -d.x * B.f[k].z + d.z * B.f[k].x;
    return fabsf(along) < PAD_HL + 1.0f && fabsf(across) < PAD_HW + 1.5f && fabsf(d.y) < 3.0f;
}

f32 boostpad_player_mul(void) {
    if (B.t <= 0) return 1.0f;
    f32 k = B.t < BOOST_FADE ? B.t / BOOST_FADE : 1.0f;
    return 1.0f + (BOOST_HERO - 1.0f) * k;
}

void boostpad_update(Play *p, f32 dt) {
    if (!B.n) return;
    PlayerState *G = p->pl;
    const Sound *roar = p->sfx->nitro;
    if (B.t > 0) B.t -= dt;
    /* Redbeard's car (not the flying helicopter) */
    int on = 0;
    if (G->in_car && G->car.on_ground && !(G->heli && !G->car.on_ground))
        for (int k = 0; k < B.n && !on && G->car.speed > 2.0f; k++) on = on_pad(k, G->car.pos, car_forward(&G->car)); /* (19-12 (3):
             * backing over the other lane's pad - the arrows against the car's nose - lit the nitro look with no speed: only forwards) */
    if (TESTENV("BRW_PAD_AT") && p->frame == atoi(TESTENV("BRW_PAD_AT")) && G->in_car) on = 1; /* (test: as if on one now) */
    if (on && !B.was_on) {
        B.t = BOOST_T;
        if (G->car.speed > 2.0f) G->car.speed *= 1.25f; /* (a kick at once - the higher top speed lets it climb on) */
        if (roar) {
            if (B.ch < 0 || !snd_playing(B.ch)) B.ch = snd_play(roar, 0.9f, 1.15f, 0, 1);
        }
        if (TESTENV("BRW_LOGPADS")) LOG("boost pad: Redbeard boosted at %.0f %.0f, speed %.1f", G->car.pos.x, G->car.pos.z, G->car.speed);
    }
    B.was_on = on;
    if (TESTENV("BRW_LOGPADS") && p->frame % 10 == 0 && G->in_car && B.t > 0) LOG("boost pad: f%d at %.0f %.0f mul %.2f speed %.1f", p->frame, G->car.pos.x, G->car.pos.z, boostpad_player_mul(), G->car.speed);
    if (B.ch >= 0) { /* his roar: loud, then away with the boost */
        if (B.t <= 0 || !G->in_car) { snd_stop(B.ch); B.ch = -1; }
        else snd_set(B.ch, 0.9f * CLAMP(B.t / BOOST_FADE, 0.0f, 1.0f), 1.0f + 0.3f * CLAMP(G->car.speed / 120.0f, 0.0f, 1.0f), 0);
    }
    /* the traffic: 40 % more for a while (traffic.c reads pad_t), a shorter roar where it is near him */
    Traffic *tr = p->traffic;
    for (int c = 0; c < tr->n; c++) {
        TrafficCar *tc = &tr->cars[c];
        if (tc->pad_t > 0) tc->pad_t -= dt;
        if (!tc->active || tc->pad_t > BOOST_T - 1.0f) continue;
        for (int k = 0; k < B.n; k++)
            if (on_pad(k, tc->pos, tc->fwd)) {
                tc->pad_t = BOOST_T;
                f32 d = v3_len(v3_sub(tc->pos, p->me));
                if (roar && d < 90.0f)
                    for (int s = 0; s < NPC_CH; s++)
                        if (B.npc_ch[s] < 0) { B.npc_ch[s] = snd_play(roar, 0.6f * (1.0f - d / 90.0f), 1.25f, 0, 1); B.npc_ch_t[s] = 1.3f; break; }
                if (TESTENV("BRW_LOGPADS")) LOG("boost pad: traffic car %d boosted on pad %d", c, k);
                break;
            }
    }
    for (int s = 0; s < NPC_CH; s++)
        if (B.npc_ch[s] >= 0 && (B.npc_ch_t[s] -= dt) <= 0) { snd_stop(B.npc_ch[s]); B.npc_ch[s] = -1; }
}

void boostpad_draw(const Play *p) {
    (void)p;
    if (!B.m) return;
    Mat4 m = m4_translate(B.org);
    r_draw_model(B.m, &m);
}
