/* The pirates' mounted minigun (round 42, BUILD_MINIGUN: bought like the cannon, 5 gold) on the hideout's top platform.
 * {X} by it = Redbeard takes the handles: the stick turns it (slowly) left/right and up/down, {FIRE} held = a stream of
 * bullets (20 a second, each one kills). It heats up while it fires: after HEAT_MAX seconds without a pause it overheats -
 * steam, a hiss, and it stays dead for OVERHEAT seconds. {X} or {Y} = let go. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "turret.h"
#include "../asset/shapes.h"
#include "builds.h"
#include "keys.h"
#include "police.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"

#define PIVOT_Y 2.3f    /* the gun's pivot above the pedestal's foot */
#define TURN_YAW 0.95f  /* rad/s at full stick: a heavy gun, turns a bit slowly */
#define TURN_PITCH 0.7f
#define RATE 0.05f      /* s between bullets */
#define RANGE 300.0f
#define SPREAD 0.018f   /* the bullets' spread; locked on far away: less, so they still hit (SPREAD_AT: within that of the target) */
#define SPREAD_AT 1.7f
#define HEAT_MAX 4.0f   /* seconds of firing without a pause */
#define OVERHEAT 5.0f   /* dead this long once it overheats */
#define COOL 0.9f
#define AIM_COS 0.985f  /* aim help cone (~10 degrees) */       /* heat lost per second while it rests */

static Model *g_body, *g_barrels, *g_puff, *g_board; /* (board: he stands on it, it turns with the gun) */
static Vec3 g_from;       /* where he came from: back there when he lets go */
static const Sound *g_brrt, *g_hiss;
static int g_on = -1; /* the build being manned (-1: none) */
static f32 g_yaw, g_pitch, g_heat, g_over, g_cd, g_spin, g_spin_v, g_flash;
static int g_firing, g_lock = -1; /* g_lock: the ped the aim help locked on to */
static Vec3 g_aim_at;
static struct { Vec3 p; f32 t, s; } g_steam[16];

static const Sound *synth(Arena *a, int n, int hiss) {
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, (size_t)n * sizeof(s16), 32);
    if (!s || !d) return NULL;
    u32 r = hiss ? 777u : 4242u;
    f32 lp = 0, hp = 0;
    for (int i = 0; i < n; i++) {
        f32 t = (f32)i / 22050.0f;
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f, v;
        if (hiss) { /* steam: bright noise, swelling in and dying away over ~1.6 s */
            hp = nz - lp;
            lp += (nz - lp) * 0.25f;
            f32 env = MIN(1.0f, t / 0.05f) * expf(-t / 0.7f);
            v = 0.9f * hp * env;
        } else { /* one bullet: a hard crack (noise) on a low thump (sine falling 120 -> 60 Hz) */
            lp += (nz - lp) * 0.45f;
            f32 env = expf(-t / 0.018f), thump = sinf(6.2831853f * (60.0f * t + 60.0f * 0.02f * (1.0f - expf(-t / 0.02f))));
            v = 1.3f * lp * env + 0.9f * thump * expf(-t / 0.03f);
        }
        d[i] = (s16)CLAMP(v * 26000.0f, -32000.0f, 32000.0f);
    }
    s->data = d;
    s->n = n;
    s->rate = 22050;
    return s;
}

void turret_init(Arena *a) {
    MeshBuilder mb;
    mb_begin(&mb, a, 4.0f); /* the gun, pivot at the origin, along +x */
    {
        static const f32 bx[5][2] = {{-1.05f, -0.95f}, {-0.85f, -1.15f}, {0.0f, -1.1f}, {0.05f, -0.4f}, {-1.05f, -0.4f}};
        sh_rod(&mb, v3(-1.4f, 0, 0), v3(0.45f, 0, 0), 0.56f, 0.6f, 10, 0x3A3C3E, 1);   /* housing */
        sh_rod(&mb, v3(0.4f, 0, 0), v3(0.65f, 0, 0), 0.6f, 0.44f, 10, 0x2A2C2E, 0);
        sh_rod(&mb, v3(-0.55f, 0, 0), v3(-0.4f, 0, 0), 0.64f, 0.64f, 10, 0xC79A3A, 1);
        sh_prof(&mb, bx, 5, -0.7f, 0.7f, 0x4A5A36, 0);   /* ammo box */
        for (int d = -1; d <= 1; d += 2) { /* two handles */
            sh_rod(&mb, v3(-1.3f, 0, 0.3f * d), v3(-2.2f, 0, 0.8f * d), 0.1f, 0.1f, 6, 0x2A2C2E, 0);
            sh_rod(&mb, v3(-2.2f, -0.25f, 0.8f * d), v3(-2.25f, 0.4f, 0.8f * d), 0.14f, 0.14f, 7, 0x5E3F26, 1);
        }
        sh_rod(&mb, v3(-0.2f, 0.55f, 0), v3(-0.2f, 0.8f, 0), 0.05f, 0.05f, 5, 0xC79A3A, 0); /* a brass ring sight */
        for (int k = 0; k < 8; k++) {
            f32 a0 = 0.7853982f * k, a1 = a0 + 0.7853982f;
            sh_rod(&mb, v3(-0.2f, 0.96f + 0.17f * sinf(a0), 0.17f * cosf(a0)), v3(-0.2f, 0.96f + 0.17f * sinf(a1), 0.17f * cosf(a1)), 0.035f, 0.035f, 4, 0xC79A3A, 0);
        }
    }
    g_body = mb_finish(&mb, "turret minigun");
    mb_begin(&mb, a, 4.0f); /* six barrels round the x axis (they spin) */
    sh_barrels(&mb, 0.6f, 3.6f, 0, 0.35f, 0.11f, 1.6f, 3.25f);
    g_barrels = mb_finish(&mb, "turret barrels");
    mb_begin(&mb, a, 6.0f);
    mb_box(&mb, v3(-4.4f, -0.3f, -2.0f), v3(0.0f, -0.02f, -0.2f), 0x7a4c22);
    g_board = mb_finish(&mb, "turret board");
    mb_begin(&mb, a, 2.0f); /* a puff of steam */
    sh_ball(&mb, v3(0, 0, 0), 0.55f, 0.5f, 7, 0xf0f0f0);
    for (int i = 0; i < mb.nv; i++) mb.v[i].rgba[3] = 120;
    g_puff = mb_finish(&mb, "steam");
    g_brrt = synth(a, 2600, 0);
    g_hiss = synth(a, 36000, 1);
    g_on = -1;
    g_heat = g_over = 0;
}

int turret_manned(void) { return g_on >= 0; }

static Vec3 pivot(const World *w, int k) { return v3_add(w->builds[k].pos, v3(0, PIVOT_Y, 0)); }
static Vec3 dir_of(f32 yaw, f32 pitch) { return v3(cosf(pitch) * cosf(yaw), sinf(pitch), -cosf(pitch) * sinf(yaw)); }
static Mat4 gun_matrix(Vec3 at, f32 yaw, f32 pitch) { /* +x along the barrels, turned by yaw, tipped by pitch */
    f32 cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    Mat4 m = {{cp * cy, sp, -cp * sy, 0, -sp * cy, cp, sp * sy, 0, sy, 0, cy, 0, at.x, at.y, at.z, 1}};
    return m;
}
static Mat4 spin_x(f32 a) {
    f32 c = cosf(a), s = sinf(a);
    Mat4 m = {{1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1}};
    return m;
}

int turret_try_mount(Play *p, Vec3 at) {
    const World *w = p->w;
    for (int k = 0; k < w->nbuilds; k++) {
        if (w->builds[k].type != BUILD_MINIGUN || !w->builds[k].bought) continue;
        Vec3 d = v3_sub(w->builds[k].pos, at);
        if (d.x * d.x + d.z * d.z > BUILD_REACH_GUN * BUILD_REACH_GUN || fabsf(d.y) > 3.0f) continue;
        g_on = k;
        g_from = at;
        g_yaw = w->builds[k].aim;
        g_pitch = -0.15f;
        p->cmb->msg_t = 3.0f;
        key_text(p->cmb->msg, sizeof p->cmb->msg, "[MINIGUN] {FIRE}: SHOOT  {X}: LET GO");
        return 1;
    }
    return 0;
}

static void shoot(Play *p, Vec3 mz, Vec3 dir) {
    World *w = p->w;
    Peds *ps = p->peds;
    Traffic *tr = p->traffic;
    f32 reach = RANGE * world_raycast(w, mz, v3_add(mz, v3_scale(dir, RANGE)));
    Vec3 end = v3_add(mz, v3_scale(dir, reach));
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD || peds_loyal(ps, i)) continue; /* (never his pirates) */
        Vec3 q = v3_add(pd->a.pos, v3(0, pd->state == PED_WALK ? 2.2f : 0.8f, 0)), pq = v3_sub(q, mz);
        f32 t = v3_dot(pq, dir);
        if (t < 0 || t > reach + 1.0f || v3_len(v3_sub(pq, v3_scale(dir, t))) > 1.7f) continue;
        peds_area_src = 1, peds_hurt(ps, i, 3, dir, 16.0f), peds_area_src = 0;
        if (TESTENV("BRW_TURRET")) LOG("turret: hit ped %d, %.0f away", i, t);
    }
    for (int k = 0; tr && k < tr->n; k++) {
        TrafficCar *tc = &tr->cars[k];
        if (!tc->active || tc->hp <= 0) continue;
        Vec3 pq = v3_sub(v3_add(tc->pos, v3(0, 2, 0)), mz);
        f32 t = v3_dot(pq, dir);
        if (t < 0 || t > reach + 2.0f || v3_len(v3_sub(pq, v3_scale(dir, t))) > 3.0f) continue;
        if (play_rnd(0, 1) < 0.35f) tc->hp -= 1, tc->hero_hit = 1; /* a car takes a short burst */
        tc->stun = 0.6f;
        tc->shot = 1;
    }
    for (int k = 0; k < POLICE_CARS; k++) {
        Vec3 pp;
        if (!police_car(k, &pp)) continue;
        Vec3 pq = v3_sub(v3_add(pp, v3(0, 2, 0)), mz);
        f32 t = v3_dot(pq, dir);
        if (t >= 0 && t <= reach + 2.0f && v3_len(v3_sub(pq, v3_scale(dir, t))) < 3.0f && play_rnd(0, 1) < 0.3f) police_hit(k, 1);
    }
    combat_tracer(p->cmb, mz, end);
    p->cmb->shot_a = mz; /* (drive.c smashes the props on the line) */
    p->cmb->shot_b = end;
    p->cmb->nshot++;
}

void turret_update(Play *p, Input *in, Actor *hero, f32 dt) {
    World *w = p->w;
    Sfx *sx = p->sfx;
    g_flash = MAX(0.0f, g_flash - dt);
    for (int i = 0; i < 16; i++) /* steam rises */
        if (g_steam[i].t > 0) { g_steam[i].t -= dt; g_steam[i].p.y += 2.2f * dt; g_steam[i].s += 0.9f * dt; }
    if (g_over > 0) {
        g_over -= dt;
        g_heat = HEAT_MAX * MAX(0.0f, g_over) / OVERHEAT;
        static f32 puff;
        if ((puff -= dt) <= 0 && g_on >= 0) {
            puff = 0.12f;
            for (int i = 0; i < 16; i++)
                if (g_steam[i].t <= 0) {
                    Vec3 d = dir_of(g_yaw, g_pitch);
                    g_steam[i].p = v3_add(pivot(w, g_on), v3_add(v3_scale(d, play_rnd(0.5f, 3.2f)), v3(play_rnd(-0.3f, 0.3f), 0.5f, play_rnd(-0.3f, 0.3f))));
                    g_steam[i].t = 1.4f;
                    g_steam[i].s = 0.5f;
                    break;
                }
        }
        if (g_over <= 0) { g_over = 0; g_heat = 0; }
    }
    if (g_on < 0) {
        g_spin_v = MAX(0.0f, g_spin_v - 30.0f * dt);
        g_spin += g_spin_v * dt;
        g_heat = MAX(0.0f, g_heat - COOL * dt);
        return;
    }
    __typeof__(w->builds[0]) *b = &w->builds[g_on];
    if (in->pressed & (BTN_X | BTN_Y | BTN_B)) { /* let go */
        in->pressed &= ~(BTN_X | BTN_Y | BTN_B);
        b->aim = g_yaw;
        hero->pos = v3_add(g_from, v3(0, 0.3f, 0)); /* (he stood out over the edge) */
        g_on = -1;
        return;
    }
    f32 sx_ = in->lx + in->rx, sy_ = in->ly + in->ry;
    g_yaw -= CLAMP(sx_, -1.0f, 1.0f) * TURN_YAW * dt;
    g_pitch = CLAMP(g_pitch + CLAMP(sy_, -1.0f, 1.0f) * TURN_PITCH * dt, -1.52f, 0.45f); /* (round 45: further down - straight below the platform) */
    if (TESTENV("BRW_TURRET_PITCH")) g_pitch = (f32)atof(plat_getenv("BRW_TURRET_PITCH")); /* (test: a fixed aim) */
    if (TESTENV("BRW_TURRET_YAW")) g_yaw = (f32)atof(plat_getenv("BRW_TURRET_YAW"));
    b->aim = g_yaw;
    Vec3 piv = pivot(w, g_on), d = dir_of(g_yaw, g_pitch), fl = v3(cosf(g_yaw), 0, -sinf(g_yaw));
    hero->pos = v3_add(b->pos, v3_add(v3_scale(fl, -3.3f), v3(fl.z * 1.2f, 0, -fl.x * 1.2f))); /* behind the handles, a step to the side (the gun shows) */
    hero->vel = v3(0, 0, 0);
    hero->yaw = g_yaw;
    hero->aim = 1.0f;
    /* aim help, like his own: the nearest visible enemy in a narrow cone round the barrels (attackers first) */
    g_lock = -1;
    f32 best = 1e9f;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *pd = &p->peds->p[i];
        if (!pd->active || pd->state == PED_DEAD || pd->hp <= 0 || peds_loyal(p->peds, i)) continue;
        Vec3 q = v3_sub(v3_add(pd->a.pos, v3(0, 2.2f, 0)), piv);
        f32 dl = v3_len(q);
        if (dl < 3.0f || dl > RANGE) continue;
        f32 c = v3_dot(q, d) / dl;
        if (c < AIM_COS) continue;
        f32 score = dl * (1.0f - c) * 40.0f + dl * 0.05f;
        if (pd->hostile || pd->brawl_t > 0 || pd->berserk) score *= 0.33f;
        if (score >= best || world_raycast(w, v3_add(piv, v3_scale(d, 3.7f)), v3_add(piv, q)) < 0.97f) continue;
        best = score;
        g_lock = i;
    }
    int giant = 0;
    Vec3 gp = p->cmb->big_at;
    if (p->cmb->big_r > 0 && (g_lock < 0 || v3_dist_xz(p->peds->p[g_lock].a.pos, piv) > 40.0f)) { /* a giant in the sights, nobody close: that one */
        Vec3 q = v3_sub(p->cmb->big_at, piv);
        f32 dl = v3_len(q);
        giant = dl < RANGE && v3_dot(q, d) / dl > MIN(AIM_COS, dl / sqrtf(dl * dl + 900.0f)); /* (anywhere on its body) */
        if (giant && world_raycast(w, v3_add(piv, v3_scale(d, 3.7f)), gp) < 0.9f) gp = p->cmb->big_top, giant = world_raycast(w, v3_add(piv, v3_scale(d, 3.7f)), gp) > 0.9f;
        if (giant) g_lock = -1;
    }
    g_aim_at = giant ? gp : g_lock >= 0 ? v3_add(p->peds->p[g_lock].a.pos, v3(0, 2.2f, 0)) : v3_add(piv, v3_scale(d, 60.0f));
    if (TESTENV("BRW_TURRET") && g_lock >= 0 && p->frame % 30 == 0) LOG("turret: locked on ped %d, %.0f away", g_lock, v3_len(v3_sub(g_aim_at, piv)));
    f32 spread = g_lock >= 0 ? MIN(SPREAD, SPREAD_AT / MAX(v3_len(v3_sub(g_aim_at, piv)), 1.0f)) : SPREAD;
    Vec3 fd = giant || g_lock >= 0 ? v3_norm(v3_sub(g_aim_at, v3_add(piv, v3_scale(d, 3.7f)))) : d;
    int want = (in->held & BTN_FIRE) != 0 && g_over <= 0;
    in->pressed &= ~(BTN_FIRE | BTN_A);
    g_spin_v = want ? MIN(40.0f, g_spin_v + 120.0f * dt) : MAX(0.0f, g_spin_v - 30.0f * dt);
    g_spin += g_spin_v * dt;
    g_firing = want;
    if (!want) {
        g_heat = MAX(0.0f, g_heat - COOL * dt);
        g_cd = 0;
        return;
    }
    g_heat += dt;
    g_cd -= dt;
    while (g_cd <= 0) {
        g_cd += RATE;
        u32 r = (u32)(play_rnd(0, 1) * 65535.0f);
        Vec3 sd = v3_norm(v3_add(fd, v3(play_rnd(-spread, spread), play_rnd(-spread, spread), play_rnd(-spread, spread))));
        shoot(p, v3_add(piv, v3_scale(d, 3.7f)), sd);
        if (g_flash <= 0) combat_explode_big(p->cmb, v3_add(piv, v3_scale(d, 4.2f)), 0.1f); /* muzzle fire (not every bullet) */
        g_flash = 0.12f;
        if (g_brrt) snd_play(g_brrt, 1.1f, 0.85f + (f32)(r % 40) / 100.0f, 0, 0);
        if (sx->shot && (r & 3) == 0) snd_play(sx->shot, 0.35f, 2.3f, 0, 0);
    }
    combat_kick(p->cmb, 0.12f, 0.35f, 0.08f);
    peds_alarm(p->peds, piv, 70.0f);
    if (g_heat >= HEAT_MAX) { /* too hot: steam, a hiss, a clunk - and a pause */
        g_over = OVERHEAT;
        g_firing = 0;
        if (g_hiss) snd_play(g_hiss, 1.6f, 1.0f, 0, 0);
        if (sx->hitenv) snd_play(sx->hitenv, 0.9f, 0.5f, 0, 0);
        p->cmb->msg_t = 2.5f;
        snprintf(p->cmb->msg, sizeof p->cmb->msg, "[MINIGUN][FIRE] OVERHEATED! WAIT A BIT");
        if (TESTENV("BRW_TURRET")) LOG("turret: overheated after %.1f s firing", HEAT_MAX);
    }
}

void turret_view(const World *w, Vec3 *eye, Vec3 *target) {
    if (g_on < 0) return;
    Vec3 d = dir_of(g_yaw, g_pitch), fl = v3(cosf(g_yaw), 0, -sinf(g_yaw)), piv = pivot(w, g_on);
    f32 back = 11.0f - 6.5f * MAX(0.0f, -g_pitch - 0.15f); /* (aiming steeply down: the camera comes forward over the gun, the
                                                           * platform's edge no longer hides what is below) */
    *eye = v3_add(piv, v3_add(v3_scale(fl, -back), v3(-fl.z * 3.0f, 5.5f - 5.0f * g_pitch, fl.x * 3.0f))); /* back, up, to the left */
    *target = v3_add(piv, v3_scale(d, 30.0f));
}

void turret_draw(const Play *p) {
    const World *w = p->w;
    for (int k = 0; k < w->nbuilds && g_body; k++) {
        const __typeof__(w->builds[0]) *b = &w->builds[k];
        if (b->type != BUILD_MINIGUN || !b->bought || v3_len(v3_sub(b->pos, p->eye)) > 300.0f) continue;
        f32 yaw = k == g_on ? g_yaw : b->aim, pitch = k == g_on ? g_pitch : -0.15f;
        Mat4 m = gun_matrix(pivot(w, k), yaw, pitch), sp = spin_x(g_spin), mb = m4_mul(&m, &sp);
        r_draw_model(g_body, &m);
        r_draw_model(g_barrels, &mb);
        if (k == g_on && g_board) { Mat4 bm = gun_matrix(b->pos, yaw, 0); r_draw_model(g_board, &bm); }
    }
    for (int i = 0; i < 16 && g_puff; i++)
        if (g_steam[i].t > 0) {
            f32 q = g_steam[i].s;
            Mat4 m = {{q, 0, 0, 0, 0, q, 0, 0, 0, 0, q, 0, g_steam[i].p.x, g_steam[i].p.y, g_steam[i].p.z, 1}};
            r_draw_model(g_puff, &m);
        }
}

void turret_hud(int sw, int sh, f32 sc, const Mat4 *vp) {
    if (g_on < 0) return;
    { /* the crosshair: where the bullets go (red = locked on) */
        const f32 *m = vp->m;
        Vec3 q = g_aim_at;
        f32 cx = m[0] * q.x + m[4] * q.y + m[8] * q.z + m[12], cy = m[1] * q.x + m[5] * q.y + m[9] * q.z + m[13];
        f32 cw = m[3] * q.x + m[7] * q.y + m[11] * q.z + m[15];
        if (cw > 0.5f) {
            f32 x = (cx / cw * 0.5f + 0.5f) * sw, y = (0.5f - cy / cw * 0.5f) * sh, r = (g_lock >= 0 ? 7 : 9) * sc, t = 1.5f * sc, l = 5 * sc;
            u32 col = g_lock >= 0 ? 0xff3020e0 : 0xffffffd0;
            r_quad2d(x - r - l, y - t * 0.5f, l, t, 0, 0, 0, 0, 0, col);
            r_quad2d(x + r, y - t * 0.5f, l, t, 0, 0, 0, 0, 0, col);
            r_quad2d(x - t * 0.5f, y - r - l, t, l, 0, 0, 0, 0, 0, col);
            r_quad2d(x - t * 0.5f, y + r, t, l, 0, 0, 0, 0, 0, col);
            r_quad2d(x - t * 0.5f, y - t * 0.5f, t, t, 0, 0, 0, 0, 0, col);
        }
    }
    f32 bw = 110 * sc, bh = 9 * sc, x = (sw - bw) * 0.5f, y = sh - 40 * sc;
    f32 k = CLAMP(g_heat / HEAT_MAX, 0.0f, 1.0f);
    u32 col = g_over > 0 ? 0xff2010ff : k > 0.75f ? 0xff3020ff : k > 0.45f ? 0xffa020ff : 0xffe040ff;
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000a0);
    r_quad2d(x + bw * 0.75f, y, bw * 0.25f, bh, 0, 0, 0, 0, 0, 0x60101080); /* the red zone */
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, col);
    font_draw_shadow(g_over > 0 ? "OVERHEATED" : "HEAT", x, y - 11 * sc, sc * 0.8f, g_over > 0 ? 0xff4030ff : 0xe0e0e0ff);
}
