/* The Ice Planet spaceship (round 53) - see spaceship.h. Modelled on the dragon (dragon.c). */
#include <stdio.h>
#include <string.h>

#include "spaceship.h"
#include "kaiju.h"
#include "spacebase.h"
#include "atmos.h"
#include "builds.h"
#include "carvis.h"
#include "police.h"
#include "iceplanet.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"

#define SHIP_S 3.0f      /* the model's scale as a vehicle (~24 long) */
#define SHIP_ANG 0.45f   /* the model's nose points this much from +x towards +z (it lies diagonally in the model) */
#define SIT_H 1.9f       /* a sitting figure: the seat this far above its feet (peds.c BENCH_SEAT) */
/* the model's own pilot (a small Ice Planet figure in the cockpit): triangles 47..76 in the index list */
#define PILOT_T0 47
#define PILOT_T1 77
#define BOLT_SPEED 230.0f /* the laser bolts (round 54): this fast on top of the ship's own speed */
#define BOLT_LIFE 1.3f
#define BOLT_N 8
#define BOLT_AIM 190.0f   /* aim help: the nearest enemy / car within this in a cone ahead */

static struct {
    Model *m;
    Mat4 L;            /* model -> vehicle space (x ahead, y up, z side; the bottom at the origin) */
    Vec3 seat;         /* the pilot's seat (vehicle space) */
    Vec3 engine;       /* the back of the engine (vehicle space): its glow */
    f32 len, top;      /* length, height of the back deck (vehicle space) */
    int ch_hum, was_flying;
    const Sound *hum, *zap, *pew;
    Model *bolt_m;
    struct { Vec3 p, v; f32 t; int who; } bolt[BOLT_N]; /* (who: 0 his ship, 1 the patrolling UFO) */
    f32 cool;
} g_sh;

/* a laser shot: a quick falling "pew" */
static const Sound *pew_sound(Arena *a) {
    enum { N = 6000 };
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    f32 ph = 0;
    for (int i = 0; i < N; i++) {
        f32 t = (f32)i / N, f = 1900.0f * expf(-t * 2.6f) + 260.0f;
        ph += 6.2831853f * f / 22050.0f;
        f32 env = MIN(1.0f, t * 60.0f) * (1.0f - t) * (1.0f - t);
        f32 v = (sinf(ph) > 0 ? 0.55f : -0.55f) * 0.5f + 0.5f * sinf(ph * 1.5f);
        d[i] = (s16)CLAMP(v * env * 22000.0f, -32000.0f, 32000.0f);
    }
    s->data = d, s->n = N, s->rate = 22050;
    return s;
}

/* the engine: a deep hum with a wobbling whine over it, 1 s loop (whole-Hz tones = seamless) */
static const Sound *hum_sound(Arena *a) {
    enum { N = 22050 };
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    u32 r = 777;
    f32 lp = 0;
    for (int i = 0; i < N; i++) {
        f32 t = (f32)i / 22050.0f, ph = 6.2831853f * t;
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f;
        lp += (nz - lp) * 0.03f;
        f32 saw = 0; /* a soft saw at 55 Hz (a few harmonics) */
        for (int h = 1; h <= 6; h++) saw += sinf(ph * 55.0f * h) / h;
        f32 wob = 0.5f + 0.5f * sinf(ph * 3.0f); /* the whine swells 3x a second */
        f32 v = 0.35f * saw + 0.25f * sinf(ph * 110.0f) + 0.18f * wob * sinf(ph * 880.0f + 2.0f * sinf(ph * 6.0f))
              + 0.10f * sinf(ph * 1320.0f) * wob + 0.6f * lp;
        d[i] = (s16)CLAMP(v * 14000.0f, -32000.0f, 32000.0f);
    }
    s->data = d, s->n = N, s->rate = 22050;
    return s;
}

/* take-off: a rising laser-like sweep with a whoosh */
static const Sound *zap_sound(Arena *a) {
    enum { N = 22050 };
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    u32 r = 99;
    f32 ph = 0, lp = 0;
    for (int i = 0; i < N; i++) {
        f32 t = (f32)i / N, f = 180.0f + 1400.0f * t * t;
        ph += 6.2831853f * f / 22050.0f;
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f;
        lp += (nz - lp) * (0.05f + 0.3f * t);
        f32 env = MIN(1.0f, t * 12.0f) * (1.0f - t);
        f32 v = (0.6f * sinf(ph) + 0.3f * sinf(ph * 2.01f) + 0.8f * lp) * env;
        d[i] = (s16)CLAMP(v * 20000.0f, -32000.0f, 32000.0f);
    }
    s->data = d, s->n = N, s->rate = 22050;
    return s;
}

void ship_init(Arena *a, const char *root) {
    memset(&g_sh, 0, sizeof g_sh);
    g_sh.ch_hum = -1;
    const Model *b0 = model_load(a, root, "menudata/singrace/line06.brm");
    if (!b0) return;
    const BrmHeader *h = b0->h;
    Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
    u16 *ix = (u16 *)arena_alloc(a, h->nidx * sizeof(u16), 32);
    if (!m || !ix) return;
    *m = *b0; /* our copy without the little pilot (Redbeard sits there) */
    memcpy(ix, b0->idx, h->nidx * sizeof(u16));
    f32 ps = 1.0f / (f32)(1 << h->pos_frac);
    Vec3 pmn = v3(1e9f, 1e9f, 1e9f), pmx = v3(-1e9f, -1e9f, -1e9f);
    for (u32 t = PILOT_T0; t < PILOT_T1 && t * 3 + 2 < h->nidx; t++) {
        for (int k = 0; k < 3; k++) {
            const BrmVert *v = &b0->verts[ix[t * 3 + k]];
            pmn = v3(MIN(pmn.x, v->pos[0] * ps), MIN(pmn.y, v->pos[1] * ps), MIN(pmn.z, v->pos[2] * ps));
            pmx = v3(MAX(pmx.x, v->pos[0] * ps), MAX(pmx.y, v->pos[1] * ps), MAX(pmx.z, v->pos[2] * ps));
        }
        ix[t * 3 + 1] = ix[t * 3 + 2] = ix[t * 3]; /* (degenerate: not drawn) */
    }
    m->idx = ix;
    m->gpu = NULL;
    r_model_upload(m, a);
    g_sh.m = m;
    /* model -> vehicle: turn the nose to +x, scale, the bottom middle to the origin */
    f32 c = cosf(SHIP_ANG), s = sinf(SHIP_ANG), S = SHIP_S;
    f32 x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f, y0 = 1e9f;
    for (u32 i = 0; i < h->nverts; i++) {
        f32 mx = b0->verts[i].pos[0] * ps, my = b0->verts[i].pos[1] * ps, mz = b0->verts[i].pos[2] * ps;
        f32 vx = c * mx + s * mz, vz = -s * mx + c * mz;
        x0 = MIN(x0, vx), x1 = MAX(x1, vx), z0 = MIN(z0, vz), z1 = MAX(z1, vz), y0 = MIN(y0, my);
    }
    f32 ox = (x0 + x1) * 0.5f, oz = (z0 + z1) * 0.5f;
    Mat4 L = {{S * c, 0, -S * s, 0, 0, S, 0, 0, S * s, 0, S * c, 0, -S * ox, -S * y0, -S * oz, 1}};
    g_sh.L = L;
    g_sh.len = (x1 - x0) * S;
    Vec3 pc = v3((pmn.x + pmx.x) * 0.5f, pmn.y, (pmn.z + pmx.z) * 0.5f); /* the pilot's legs/bottom */
    g_sh.seat = m4_point(&L, pc);
    g_sh.seat.y = (-0.55f - y0) * S; /* (his seat: the pilot's hips) */
    g_sh.engine = v3(x0 * S - ox * S + 0.5f, 1.2f * S * 0.6f, 0);
    g_sh.top = (pmx.y - y0) * S * 0.45f;
    g_sh.hum = hum_sound(a);
    g_sh.zap = zap_sound(a);
    g_sh.pew = pew_sound(a);
    MeshBuilder mb;
    if (mb_begin(&mb, a, 10.0f)) { /* a laser bolt along +x: a long orange glowing bar with a bright core */
        mb.alpha_rgb = 1;
        mb_box(&mb, v3(-8.0f, -1.1f, -1.1f), v3(8.0f, 1.1f, 1.1f), 0x80FF5A00); /* (a see-through orange sheath) */
        mb_box(&mb, v3(-7.2f, -0.6f, -0.6f), v3(7.6f, 0.6f, 0.6f), 0xFFFF7A10);
        mb_box(&mb, v3(-6.0f, -0.25f, -0.25f), v3(7.9f, 0.25f, 0.25f), 0xFFFFD090);
        g_sh.bolt_m = mb_finish(&mb, "ship laser bolt");
    }
    LOG("spaceship: %.1f long, seat %.1f %.1f %.1f", g_sh.len, g_sh.seat.x, g_sh.seat.y, g_sh.seat.z);
}

void ship_draw_vehicle(const Mat4 *cm, int flying) {
    if (!g_sh.m) return;
    Mat4 m = m4_mul(cm, &g_sh.L);
    r_draw_model(g_sh.m, &m);
    if (flying) { /* the engine glows */
        Vec3 e = m4_point(cm, g_sh.engine);
        atmos_glow(e, 3.2f, 0.9f);
    }
}

Vec3 ship_seat(const Mat4 *cm) {
    Vec3 p = m4_point(cm, g_sh.seat);
    const f32 h = SIT_H + 0.8f; /* (a little down into the cockpit) */
    return v3(p.x - cm->m[4] * h, p.y - cm->m[5] * h, p.z - cm->m[6] * h);
}

void ship_ride(f32 *back, f32 *row, f32 *side, f32 *up, f32 *rise) {
    *back = g_sh.seat.x - 3.9f;
    *row = 2.3f;
    *side = 1.25f;
    *up = g_sh.seat.y + 0.3f - SIT_H;
    *rise = 1.3f; /* (each row further back a little higher: the engine block) */
}

int ship_owned(const PlayerState *pl) {
    if (pl->in_car && pl->heli == 3) return 1;
    for (int i = 0; i < pl->nparked; i++)
        if (pl->parked[i].heli == 3) return 1;
    return 0;
}

/* where to shoot: the nearest enemy person or car in a cone ahead (else straight ahead, a little down in the air) */
static Vec3 bolt_dir(Play *p, Vec3 from, Vec3 f, int flying) {
    Vec3 best = v3_norm(v3(f.x, flying ? -0.03f : 0.0f, f.z)); /* (almost level: a dive hid them behind the hull in the chase camera) */
    f32 bd = BOLT_AIM;
    Peds *ps = p->peds;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD || peds_loyal(ps, i)) continue;
        Vec3 d = v3_sub(v3_add(pd->a.pos, v3(0, 2.0f, 0)), from);
        f32 l = v3_len(d);
        if (l < 4.0f || l > bd || v3_dot(d, f) < 0.9f * l) continue;
        bd = l, best = v3_scale(d, 1.0f / l);
    }
    for (int k = 0; k < p->traffic->n; k++) {
        const TrafficCar *tc = &p->traffic->cars[k];
        if (!tc->active || tc->hp <= 0) continue;
        Vec3 d = v3_sub(v3_add(tc->pos, v3(0, 1.5f, 0)), from);
        f32 l = v3_len(d);
        if (l < 4.0f || l > bd || v3_dot(d, f) < 0.9f * l) continue;
        bd = l, best = v3_scale(d, 1.0f / l);
    }
    return best;
}

static void bolts_update(Play *p, int fire, f32 dt) {
    PlayerState *pl = p->pl;
    World *w = p->w;
    int riding = pl->in_car && pl->heli == 3;
    g_sh.cool -= dt;
    if (fire && riding && g_sh.cool <= 0) { /* two bolts, one from each side of the nose */
        Mat4 cm = car_matrix(&pl->car);
        Vec3 f = car_forward(&pl->car);
        Vec3 side = v3(cm.m[8], cm.m[9], cm.m[10]);
        Vec3 nose = m4_point(&cm, v3(g_sh.len * 0.15f, 1.6f, 0));
        Vec3 dir = bolt_dir(p, nose, f, !pl->car.on_ground);
        int made = 0;
        for (int q = 0; q < BOLT_N && made < 2; q++) {
            if (g_sh.bolt[q].t > 0) continue;
            f32 sd = made ? 6.5f : -6.5f; /* (the wing guns: in the chase camera's view beside the hull) */
            g_sh.bolt[q].p = v3_add(nose, v3_scale(side, sd));
            g_sh.bolt[q].v = v3_add(v3_scale(dir, BOLT_SPEED), v3_scale(f, MAX(0.0f, pl->car.speed)));
            g_sh.bolt[q].t = BOLT_LIFE;
            g_sh.bolt[q].who = 0;
            made++;
        }
        if (made) {
            g_sh.cool = SHIP_LASER_COOL;
            if (g_sh.pew) snd_play(g_sh.pew, 1.1f, play_rnd(0.92f, 1.08f), 0, 0);
            if (TESTENV("BRW_SHIP")) LOG("ship laser: fired %d", made);
        }
    }
    for (int q = 0; q < BOLT_N; q++) {
        if (g_sh.bolt[q].t <= 0) continue;
        g_sh.bolt[q].t -= dt;
        Vec3 old = g_sh.bolt[q].p, np = v3_add(old, v3_scale(g_sh.bolt[q].v, dt));
        f32 rc = world_raycast(w, old, np);
        int hit = g_sh.bolt[q].t <= 0 ? 0 : rc < 1.0f ? 1 : 0;
        if (hit) np = v3_lerp(old, np, rc);
        GroundHit gh;
        if (!hit && g_sh.bolt[q].t > 0 && world_ground(w, np.x, np.z, old.y + 1.0f, &gh) && np.y < gh.y + 0.3f) hit = 1, np.y = gh.y + 0.3f;
        Vec3 seg = v3_sub(np, old);
        f32 sl2 = v3_dot(seg, seg) + 1e-6f;
        Peds *ps = p->peds;
        int hit_ped = -1;
        for (int i = 0; i < MAX_PEDS && !hit; i++) { /* people near the bolt's path this frame */
            Ped *pd = &ps->p[i];
            if (!pd->active || pd->state == PED_DEAD || peds_loyal(ps, i)) continue;
            if (g_sh.bolt[q].who && !spacebase_ufo_enemy(ps, i)) continue;
            Vec3 c = v3_add(pd->a.pos, v3(0, 2.0f, 0));
            f32 t = CLAMP(v3_dot(v3_sub(c, old), seg) / sl2, 0.0f, 1.0f);
            Vec3 d = v3_sub(c, v3_add(old, v3_scale(seg, t)));
            if (v3_dot(d, d) < 2.4f * 2.4f) hit = 2, np = c, hit_ped = i;
        }
        for (int k = 0; k < p->traffic->n && !hit && !g_sh.bolt[q].who; k++) {
            TrafficCar *tc = &p->traffic->cars[k];
            if (!tc->active) continue;
            Vec3 c = v3_add(tc->pos, v3(0, 1.5f, 0));
            f32 t = CLAMP(v3_dot(v3_sub(c, old), seg) / sl2, 0.0f, 1.0f);
            Vec3 d = v3_sub(c, v3_add(old, v3_scale(seg, t)));
            if (v3_dot(d, d) < 3.6f * 3.6f) hit = 3, np = c;
        }
        for (int k = 0; k < 4 && !hit && !g_sh.bolt[q].who; k++) {
            Vec3 pc;
            if (!police_car(k, &pc)) continue;
            Vec3 c = v3_add(pc, v3(0, 1.5f, 0));
            f32 t = CLAMP(v3_dot(v3_sub(c, old), seg) / sl2, 0.0f, 1.0f);
            Vec3 d = v3_sub(c, v3_add(old, v3_scale(seg, t)));
            if (v3_dot(d, d) < 3.6f * 3.6f) hit = 4, np = c;
        }
        if (!hit && !g_sh.bolt[q].who && kaiju_inside(np, 1.0f)) hit = 5;
        g_sh.bolt[q].p = np;
        if (hit) {
            g_sh.bolt[q].t = 0;
            if (g_sh.bolt[q].who && hit == 2) { /* (the UFO: no blast that could hurt him or the Ice Planet people - just the one) */
                peds_npc_src = 1; /* (not Redbeard's doing: no police) */
                peds_hurt(ps, hit_ped, 2, /* (round 58: 2 - Blacktron (hp 3) takes two; before 99 ended every raid in seconds) */ v3_norm(g_sh.bolt[q].v), 12.0f);
                peds_npc_src = 0;
                combat_explode_big(p->cmb, np, 0.6f);
                if (TESTENV("BRW_LOGUFO")) LOG("ufo: hit ped %d", hit_ped);
            } else if (g_sh.bolt[q].who) combat_explode_big(p->cmb, np, 0.4f);
            else play_blast(p, np, 7.0f, 0.8f); /* (a small blast: whoever was hit and what stands right by) */
            if (TESTENV("BRW_SHIP")) LOG("ship laser: hit %d at %.0f %.1f %.0f", hit, np.x, np.y, np.z);
        }
    }
}

void ship_bolt(Play *p, Vec3 from, Vec3 dir, int who) {
    for (int q = 0; q < BOLT_N; q++) {
        if (g_sh.bolt[q].t > 0) continue;
        g_sh.bolt[q].p = from;
        g_sh.bolt[q].v = v3_scale(v3_norm(dir), BOLT_SPEED);
        g_sh.bolt[q].t = BOLT_LIFE;
        g_sh.bolt[q].who = who;
        if (g_sh.pew) {
            f32 d = v3_len(v3_sub(from, p->eye));
            if (d < 220.0f) snd_play(g_sh.pew, 1.1f * (1.0f - d / 220.0f), play_rnd(0.8f, 0.9f), 0, 0);
        }
        return;
    }
}
const Sound *ship_hum(void) { return g_sh.hum; }

void ship_update(Play *p, int fire, f32 dt) {
    World *w = p->w;
    PlayerState *pl = p->pl;
    if (!g_sh.m || w->ship_home.y == 0) return;
    bolts_update(p, fire, dt);
    int k = builds_find(w, BUILD_SHIP), own = ship_owned(pl);
    if (k >= 0) {
        if (own && !w->builds[k].bought) builds_set(w, k, 1); /* (one from the save file, on a heli pad) */
        else if (!own && w->builds[k].bought && pl->nparked < MAX_PARKED) { /* just bought - or lost: at its place, his */
            int vis = carvis_find("cr");
            pl->parked[pl->nparked++] = (Parked){vis < 0 ? 0 : vis, w->ship_home, w->ship_yaw, 3, 0, 0, 0, 0, {0}, 0};
        }
    }
    int riding = pl->in_car && pl->heli == 3, flying = riding && !pl->car.on_ground;
    if (riding && g_sh.hum) { /* the engine: hums, higher and louder with speed and in the air */
        f32 sp = fabsf(pl->car.speed) / (62.0f * SHIP_SPEED_MUL);
        f32 pitch = 0.75f + sp * 0.45f + (flying ? 0.12f : 0.0f) + (pl->car.vy > 2.0f ? 0.08f : 0.0f);
        f32 vol = (flying ? 0.32f : 0.16f) + sp * 0.18f;
        if (g_sh.ch_hum < 0 || !snd_playing(g_sh.ch_hum)) g_sh.ch_hum = snd_play(g_sh.hum, vol, pitch, 0, 1);
        snd_set(g_sh.ch_hum, vol, pitch, 0);
        if (flying && !g_sh.was_flying && g_sh.zap) snd_play(g_sh.zap, 0.9f, play_rnd(0.95f, 1.1f), 0, 0);
    } else if (g_sh.ch_hum >= 0) {
        snd_stop(g_sh.ch_hum);
        g_sh.ch_hum = -1;
    }
    g_sh.was_flying = flying;
}

void ship_draw(const Play *p) {
    const World *w = p->w;
    for (int q = 0; q < BOLT_N && g_sh.bolt_m; q++) { /* the laser bolts, lying along their flight */
        if (g_sh.bolt[q].t <= 0) continue;
        Vec3 f = v3_norm(g_sh.bolt[q].v), u = v3_cross(f, v3(0, 1, 0));
        if (v3_len(u) < 1e-3f) u = v3(1, 0, 0);
        u = v3_norm(u);
        Vec3 up = v3_cross(u, f), c = g_sh.bolt[q].p;
        Mat4 m = {{f.x, f.y, f.z, 0, up.x, up.y, up.z, 0, u.x, u.y, u.z, 0, c.x, c.y, c.z, 1}};
        r_draw_model(g_sh.bolt_m, &m);
        atmos_glow(c, 3.2f, 0.75f);
    }
    if (builds_music_playing() && w->music_at.y != 0 && !world_planet_hides(w, p->eye, w->music_at)) { /* the music player's speakers pulse with an orange light */
        f32 c = cosf(w->music_yaw), s = sinf(w->music_yaw), beat = 0.5f + 0.5f * sinf((f32)p->now * 8.4f);
        for (int k = -1; k <= 1; k += 2) {
            Vec3 sp = v3_add(w->music_at, v3(c * k * 1.15f + s * -1.3f, 0.0f, -s * k * 1.15f + c * -1.3f)); /* (local (x, -1.3 ahead) -> world) */
            atmos_glow(sp, 0.9f + 0.5f * beat, 0.35f + 0.35f * beat);
        }
    }
    if (!g_sh.m || w->ship_home.y == 0 || ship_owned(p->pl)) return;
    Vec3 d = v3_sub(w->ship_home, p->eye);
    if (v3_dot(d, d) > 400.0f * 400.0f) return;
    Mat4 cm = yaw_matrix(w->ship_home, w->ship_yaw);
    ship_draw_vehicle(&cm, 0);
}
