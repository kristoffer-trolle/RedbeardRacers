/* the Ice Planet buggy's chainsaw (sawcar.h) */
#include "sawcar.h"
#include "atmos.h"
#include "carvis.h"

#include <math.h>

#define SAW_REACH 11.9f /* from the blade (the hand-held one: 9.9 from Redbeard) */
#define SAW_EVERY 0.42f /* seconds between cuts, as by hand */
static struct { f32 cool, on, shield; } S;

int sawcar_is(int vis) {
    const CarVis *cv = carvis_get(vis);
    return cv && cv->saw_r > 0;
}
int sawcar_shield(void) { return S.shield > 0; }

void sawcar_update(Play *p, int held, f32 dt) {
    PlayerState *pl = p->pl;
    S.cool -= dt, S.shield -= dt;
    int run = held && pl->in_car && !pl->heli && sawcar_is(pl->vis);
    S.on = run ? MIN(1.0f, S.on + dt * 6.0f) : MAX(0.0f, S.on - dt * 3.0f);
    if (!run || S.cool > 0) return;
    S.cool = SAW_EVERY;
    if (p->sfx->saw) snd_play(p->sfx->saw, 0.85f, play_rnd(0.88f, 0.98f), 0, 0);
    Mat4 m = car_matrix(&pl->car);
    Vec3 f = car_forward(&pl->car), at = m4_point(&m, carvis_get(pl->vis)->saw_c);
    Peds *ps = p->peds;
    int np = 0, nc = 0, nb = 0;
    for (int i = 0; i < MAX_PEDS; i++) { /* everyone in the half circle in front of the blade and those right at it */
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD || pd->state == PED_FLY || peds_loyal(ps, i)) continue;
        Vec3 d = v3_sub(pd->a.pos, at);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z);
        if (dl > SAW_REACH || fabsf(pd->a.pos.y - pl->car.pos.y) > 4.0f || (dl > 3.0f && (d.x * f.x + d.z * f.z) / dl < -0.05f)) continue;
        peds_hurt(ps, i, 99, f, 6.0f);
        np++;
    }
    for (int k = 0; k < p->traffic->n; k++) { /* cars: the nearest things a saw can wreck */
        TrafficCar *tc = &p->traffic->cars[k];
        if (!tc->active || tc->hp <= 0 || tc->frozen_t > 0) continue;
        Vec3 d = v3_sub(tc->pos, at);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z);
        if (dl > SAW_REACH + 3.0f || fabsf(tc->pos.y - pl->car.pos.y) > 4.0f || (dl > 4.0f && (d.x * f.x + d.z * f.z) / dl < 0.3f)) continue;
        tc->dents += 9.0f;
        while (tc->dents >= 0.999f && tc->hp > 0) tc->dents -= 1.0f, tc->hp--, tc->hero_hit = 1;
        tc->hit_t = 0.3f, tc->shot = 1;
        tc->stun = MAX(tc->stun, 1.0f);
        S.shield = 0.5f;
        nc++;
        break; /* (one car a cut) */
    }
    for (int b = 0; b < p->w->nbrk; b++) {
        Vec3 d = v3_sub(p->w->brk[b].p, at);
        f32 rr = p->w->brk[b].r + 3.5f, y = p->w->brk[b].p.y - pl->car.pos.y;
        if (d.x * d.x + d.z * d.z < rr * rr && y > -4.0f && y < 3.0f && smash_prop(p->w, b, f, 14.0f)) nb++;
    }
    nb += smash_signs(ps, at, v3_add(at, v3_scale(f, 5.0f)), 1.5f, f, 14.0f);
    if (nb && p->sfx->hitenv) snd_play(p->sfx->hitenv, 0.9f, 2.2f, 0, 0);
    if (np || nc) {
        if (p->sfx->punch) snd_play(p->sfx->punch, 0.8f, 1.0f, 0, 0);
        peds_alarm(ps, at, 35.0f);
        combat_kick(p->cmb, 0.15f, 0.4f, 0.08f);
    }
    if (np || nc || nb) LOG("saw car: cut %d people, %d cars, %d props", np, nc, nb);
}

void sawcar_glow(const Mat4 *car, int vis, int own, Vec3 eye, f32 now) {
    const CarVis *cv = carvis_get(vis);
    if (!cv || cv->saw_r <= 0) return;
    Vec3 c = m4_point(car, cv->saw_c);
    if (v3_dist_xz(c, eye) > 220.0f) return;
    f32 on = own ? S.on : 0.0f, r = cv->saw_r;
    f32 k = 0.9f + 0.1f * sinf(now * 3.0f) + on * (0.35f + 0.2f * sinf(now * 47.0f)); /* (breathes; flickers while it cuts) */
    atmos_oglow(c, r * 3.6f * k, on > 0.3f ? 1.0f : 0.75f, 220.0f);
    atmos_oglow(c, r * 1.7f * k, 1.0f, 180.0f);
}
