/* 18-12: the pirate base's see-through fence (see basefence.h) */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>

#include "basefence.h"
#include "builds.h"
#include "peds.h"
#include "combat.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include "lang.h"

#define FH 6.5f     /* the fence's height */
#define NFL 160     /* the ring's points (World.base_fl): 10 steps a piece */
static struct {
    int ok, was_up;
    Vec3 p[NFL];    /* the ring, on the ground */
    f32 x0, z0, x1, z1; /* its box */
    Model *m[FENCE_SEGS];
    Model *rubble; /* 22-12: broken planks on the ground where a piece is gone */
    Vec3 org[FENCE_SEGS];
    f32 hp[FENCE_SEGS], hit_t[FENCE_SEGS];
    Vec3 prev[MAX_PEDS];
    u8 prev_ok[MAX_PEDS];
    f32 bang_snd;
} F;

void basefence_init(Arena *a, const World *w) {
    memset(&F, 0, sizeof F);
    if (w->base_ha <= 0 || builds_find(w, BUILD_FENCE) < 0) return;
    F.x0 = F.z0 = 1e9f, F.x1 = F.z1 = -1e9f;
    for (int k = 0; k < NFL; k++) {
        Vec3 q = w->base_fl[k];
        GroundHit g;
        if (world_ground(w, q.x, q.z, q.y + 4.0f, &g)) q.y = g.y; /* (the ground: not the beam of the gate over the way in) */
        F.p[k] = q;
        F.x0 = MIN(F.x0, q.x), F.x1 = MAX(F.x1, q.x), F.z0 = MIN(F.z0, q.z), F.z1 = MAX(F.z1, q.z);
    }
    for (int s = 0; s < FENCE_SEGS; s++) {
        /* the model: a faint see-through dark red panel over the ground (both faces), a little stronger band along its top */
        MeshBuilder mb;
        Vec3 o = F.p[s * 10];
        F.org[s] = o;
        f32 ext = 0;
        for (int i = 0; i <= 10; i++) { Vec3 d = v3_sub(F.p[(s * 10 + i) % NFL], o); ext = MAX(ext, MAX(fabsf(d.x), MAX(fabsf(d.z), fabsf(d.y)))); }
        if (!mb_begin(&mb, a, ext + FH + 4.0f)) continue;
        for (int i = 0; i < 10; i++) {
            Vec3 q0 = v3_sub(F.p[(s * 10 + i) % NFL], o), q1 = v3_sub(F.p[(s * 10 + i + 1) % NFL], o);
            Vec3 lo0 = v3_add(q0, v3(0, -0.5f, 0)), lo1 = v3_add(q1, v3(0, -0.5f, 0)), hi0 = v3_add(q0, v3(0, FH - 0.6f, 0)), hi1 = v3_add(q1, v3(0, FH - 0.6f, 0));
            Vec3 top0 = v3_add(q0, v3(0, FH, 0)), top1 = v3_add(q1, v3(0, FH, 0));
            mb_quad(&mb, lo0, lo1, hi1, hi0, 0x5a0c0c, 1.0f);
            mb_quad(&mb, hi0, hi1, lo1, lo0, 0x5a0c0c, 1.0f);
            mb_quad(&mb, hi0, hi1, top1, top0, 0x8a1414, 1.0f);
            mb_quad(&mb, top0, top1, hi1, hi0, 0x8a1414, 1.0f);
        }
        for (int i = 0; i < mb.nv; i++) mb.v[i].rgba[3] = (u8)(i % 16 < 8 ? 40 : 100); /* (panel very faint, top band a little stronger) */
        F.m[s] = mb_finish(&mb, "base fence");
        F.hp[s] = FENCE_HP;
    }
    { /* 22-12: the rubble - dark red planks lying every which way, a few metres across (drawn three times along a broken piece) */
        MeshBuilder mb;
        if (mb_begin(&mb, a, 8.0f)) {
            static const f32 k_pl[7][4] = {{-2.6f, -1.0f, 2.4f, 0.5f}, {-0.4f, 0.9f, 0.6f, 2.2f}, {1.2f, -2.0f, 2.8f, -1.6f},
                                          {-2.2f, 1.6f, -0.8f, 2.6f}, {0.2f, -0.6f, 1.6f, 0.9f}, {-1.4f, -2.4f, -1.0f, -0.6f}, {1.9f, 0.4f, 2.3f, 2.4f}};
            for (int i = 0; i < 7; i++) {
                f32 y = 0.05f + 0.22f * (i % 3);
                mb_box(&mb, v3(k_pl[i][0], y, k_pl[i][1]), v3(k_pl[i][2], y + 0.22f, k_pl[i][3]), i & 1 ? 0xb03020 : 0x9a6a3a);
            }
            F.rubble = mb_finish(&mb, "fence rubble");
        }
    }
    F.ok = 1;
    if (plat_getenv("BRW_SITES")) {
        LOG("base fence: %d pieces, box %.0f %.0f .. %.0f %.0f", FENCE_SEGS, F.x0, F.z0, F.x1, F.z1);
        for (int k = 0; k < NFL; k += 5) LOG("base fence point %d: %.1f %.1f %.1f", k, F.p[k].x, F.p[k].y, F.p[k].z);
    }
}


static int inside(Vec3 q) { /* within the ring (ground plane) */
    if (q.x < F.x0 || q.x > F.x1 || q.z < F.z0 || q.z > F.z1) return 0;
    int in = 0;
    for (int i = 0, j = NFL - 1; i < NFL; j = i++) {
        const Vec3 *a = &F.p[i], *b = &F.p[j];
        if ((a->z > q.z) != (b->z > q.z) && q.x < (b->x - a->x) * (q.z - a->z) / (b->z - a->z) + a->x) in = !in;
    }
    return in;
}
static int seg_at(Vec3 q) { /* the piece nearest a point */
    int best = 0;
    f32 bd = 1e18f;
    for (int k = 0; k < NFL; k++) {
        Vec3 a = F.p[k], ab = v3_sub(F.p[(k + 1) % NFL], a), aq = v3_sub(q, a);
        ab.y = aq.y = 0;
        f32 t = CLAMP(v3_dot(aq, ab) / MAX(v3_dot(ab, ab), 1e-3f), 0.0f, 1.0f);
        Vec3 d = v3_sub(aq, v3_scale(ab, t));
        f32 dd = d.x * d.x + d.z * d.z;
        if (dd < bd) bd = dd, best = k / 10;
    }
    return best;
}

void basefence_update(Play *p, f32 dt) {
    if (!F.ok) return;
    World *w = p->w;
    int b = builds_find(w, BUILD_FENCE);
    if (p->frame == 5 && TESTENV("BRW_FENCE")) builds_set(w, b, 1); /* test: bought at once */
    int up = b >= 0 && w->builds[b].bought;
    if (p->frame == 7 && up && TESTENV("BRW_FENCE_HOLE")) { /* test: piece n broken (22-12: how a hole looks) */
        int s = atoi(TESTENV("BRW_FENCE_HOLE")) % FENCE_SEGS;
        F.hp[s] = 0, F.was_up = 1;
        LOG("fence: test hole %d at %.0f %.0f", s, F.p[s * 10 + 5].x, F.p[s * 10 + 5].z);
    }
    if (up && !F.was_up)
        for (int s = 0; s < FENCE_SEGS; s++) F.hp[s] = FENCE_HP; /* (just bought: all of it) */
    F.was_up = up;
    Peds *ps = p->peds;
    int banged = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD) { F.prev_ok[i] = 0; continue; }
        Vec3 now = pd->a.pos;
        int foe = (pd->hostile || pd->raider || pd->army || pd->shadow) && !peds_loyal(ps, i);
        /* 19-12: with the fence up NOBODY but the pirates (and Redbeard's own: soldiers, turned/freed pirates) comes in -
         * they just can't get through; only the event bosses (Shadow Redbeard, Basil-Brine) knock it down. (The ambulance's medics
         * may: they fetch the dead pirates.) */
        int keep_out = !peds_loyal(ps, i) && !pd->freed && !pd->medic && !pd->seated && !pd->nursery && !pd->held;
        if (up && keep_out && !F.prev_ok[i] && pd->state == PED_WALK && inside(now)) { /* 19-12 (3: the bosses walked right in):
            * a figure that APPEARS inside (the knights' army turning from numbers into figures by Redbeard - after he died and woke in
            * the base, Basil-Brine's / the chief's figure) - out through the nearest piece, if it stands */
            int s = seg_at(now);
            if (F.hp[s] > 0) {
                int best = 0;
                f32 bd = 1e18f;
                Vec3 c = v3(0, 0, 0);
                for (int k = 0; k < NFL; k++) {
                    f32 dx = F.p[k].x - now.x, dz = F.p[k].z - now.z;
                    if (dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = k;
                    c = v3_add(c, F.p[k]);
                }
                c = v3_scale(c, 1.0f / NFL);
                Vec3 o = v3_sub(F.p[best], c);
                o.y = 0;
                o = v3_scale(v3_norm(o), 4.0f);
                pd->a.pos = v3_add(F.p[best], v3(o.x, 0.4f, o.z));
                pd->a.vel = v3(0, 0, 0), pd->vel = v3(0, 0, 0);
                if (TESTENV("BRW_LOGFENCE")) LOG("fence: ped %d appeared inside at %.0f %.0f - put out at %.0f %.0f (boss %d)", i, now.x, now.z, pd->a.pos.x, pd->a.pos.z, pd->shadow);
                now = pd->a.pos;
            }
        } else if (up && keep_out && F.prev_ok[i]) {
            Vec3 pr = F.prev[i];
            int was_in = inside(pr), is_in = inside(now);
            if (!was_in && is_in && pd->state == PED_WALK) { /* stepping in over the line (or put in by a boss's 'stuck' jump) */
                int s = seg_at(now);
                if (F.hp[s] > 0) {
                    pd->a.pos.x = pr.x, pd->a.pos.z = pr.z; /* back out */
                    pd->a.vel.x = pd->a.vel.z = 0;
                    pd->vel.x = pd->vel.z = 0;
                    if (TESTENV("BRW_LOGFENCE") && p->frame % 30 == 0) LOG("fence: kept ped %d out at %.0f %.0f (foe %d, boss %d)", i, now.x, now.z, foe, pd->shadow);
                    if (pd->shadow || pd->army) { /* (only the event bosses break it: 15 s a piece; 19-12 (3): the knights' army too, a
                                                   * knight a third as hard - many of them) */
                        F.hp[s] -= dt * (pd->shadow ? 3.0f : 0.3f);
                        F.hit_t[s] = 0.15f;
                        banged = 1;
                    }
                    if (F.hp[s] <= 0) {
                        F.hp[s] = 0;
                        if (v3_len(v3_sub(p->me, now)) < 260.0f) {
                            p->cmb->msg_t = 3.0f;
                            snprintf(p->cmb->msg, sizeof p->cmb->msg, "[SHIELD][X] THE ENEMIES BROKE A HOLE IN THE FENCE!");
                        }
                        if (p->sfx->boom) snd_play(p->sfx->boom, 0.7f, 1.4f, 0, 0);
                        if (TESTENV("BRW_LOGFENCE")) LOG("fence: piece %d broken", s);
                    }
                    now = pd->a.pos;
                }
            }
        }
        if (foe && TESTENV("BRW_LOGFENCE") && p->frame % 60 == 0) LOG("fence: foe %d at %.0f %.0f (in %d, state %d, hp %d)", i, now.x, now.z, inside(now), pd->state, pd->hp);
        F.prev[i] = now, F.prev_ok[i] = 1;
    }
    for (int s = 0; s < FENCE_SEGS; s++) if (F.hit_t[s] > 0) F.hit_t[s] -= dt;
    if (banged && (F.bang_snd -= dt) <= 0) { /* a dull knock now and then (near him: loud) */
        F.bang_snd = 0.6f;
        if (p->sfx->hitenv) snd_play(p->sfx->hitenv, 0.35f, 0.7f, 0, 0);
    }
    if (TESTENV("BRW_LOGFENCE") && p->frame % 60 == 0) {
        char b2[160]; int n = 0;
        for (int s = 0; s < FENCE_SEGS; s++) n += snprintf(b2 + n, sizeof b2 - (size_t)n, "%.0f ", F.hp[s]);
        LOG("fence: up %d, hp %s", up, b2);
    }
}

void basefence_draw(const Play *p) {
    if (!F.ok || !F.was_up) return;
    for (int s = 0; s < FENCE_SEGS; s++) { /* 22-12: a hole shows: planks on the ground and a big arrow over it (he could not find it) */
        if (F.hp[s] > 0) continue;
        Vec3 mid = F.p[s * 10 + 5], d = v3_sub(mid, p->eye);
        if (v3_dot(d, d) > 700.0f * 700.0f) continue;
        for (int i = 1; i < 10 && F.rubble; i += 3) {
            Vec3 q = F.p[s * 10 + i];
            f32 an = (f32)(s * 7 + i) * 1.3f, c = cosf(an), sn = sinf(an);
            const f32 k = 1.5f;
            Mat4 m = {{c * k, 0, -sn * k, 0, 0, k, 0, 0, sn * k, 0, c * k, 0, q.x, q.y, q.z, 1}};
            r_draw_model(F.rubble, &m);
        }
        combat_marker_big(v3_add(mid, v3(0, 3.0f, 0)), (f32)p->now, 2.0f);
    }
    r_depth_write(0);
    for (int s = 0; s < FENCE_SEGS; s++) {
        if (!F.m[s] || F.hp[s] <= 0) continue;
        Vec3 d = v3_sub(F.p[s * 10 + 5], p->eye);
        if (v3_dot(d, d) > 420.0f * 420.0f) continue;
        Mat4 m = m4_translate(F.org[s]);
        r_draw_model(F.m[s], &m);
        if (F.hit_t[s] > 0) { r_blend_add(1); r_draw_model(F.m[s], &m); r_blend_add(0); } /* (flashes as it is hit) */
    }
    r_depth_write(1);
}

int basefence_near_hole(const Play *p) {
    if (!F.ok || !F.was_up) return -1;
    int best = -1;
    f32 bd = 12.0f * 12.0f;
    for (int s = 0; s < FENCE_SEGS; s++) {
        if (F.hp[s] > 0) continue;
        /* nearest point on the piece */
        for (int i = 0; i <= 10; i++) {
            Vec3 q = F.p[(s * 10 + i) % NFL];
            f32 dx = q.x - p->me.x, dz = q.z - p->me.z, dd = dx * dx + dz * dz;
            if (dd < bd && fabsf(q.y - p->me.y) < 8.0f) bd = dd, best = s;
        }
    }
    return best;
}

int basefence_fix(Play *p, int s) {
    if (s < 0 || s >= FENCE_SEGS || F.hp[s] > 0) return 0;
    Combat *cmb = p->cmb;
    cmb->msg_t = 2.5f;
    if (cmb->gold < FENCE_FIX_PRICE) {
        snprintf(cmb->msg, sizeof cmb->msg, T("[GOLD][X] YOU NEED %d MORE GOLD"), FENCE_FIX_PRICE - cmb->gold);
        return 0;
    }
    cmb->gold -= FENCE_FIX_PRICE;
    F.hp[s] = FENCE_HP;
    snprintf(cmb->msg, sizeof cmb->msg, "[SHIELD][OK] THE FENCE IS WHOLE AGAIN!");
    if (p->sfx->coin) snd_play(p->sfx->coin, 1.0f, 1.0f, 0, 0);
    if (p->sfx->magic) snd_play(p->sfx->magic, 0.7f, 1.2f, 0, 0);
    return 1;
}
