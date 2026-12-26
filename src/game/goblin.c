/* the treasure goblin: the clock, where he turns up, his sparkles, his escape (see goblin.h; his mind: peds.c goblin_walk) */
#include "goblin.h"
#include "atmos.h"
#include "../platform/platform.h"
#include "../audio/audio.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define GOBLIN_LONELY 60.0f  /* not found in this long, or Redbeard further off than GOBLIN_LOST: he turns up somewhere else near him */
#define GOBLIN_LOST 95.0f
#define GOBLIN_AGAIN 4.0f

static struct { double clock, next, every; int slot; f32 life, spark, giggle, ran, still, tick; Vec3 last; } G = {.slot = -1};

static void gone(Play *p, Ped *pd, int escaped) {
    Combat *c = p->cmb;
    combat_magic_size(c, v3_add(pd->a.pos, v3(0, 1.8f, 0)), 2.4f);
    if (p->sfx->magic) snd_play(p->sfx->magic, 0.9f, 1.3f, 0, 0);
    if (escaped) {
        snprintf(c->msg, sizeof c->msg, "[GOLD][X] THE GOLD GOBLIN GOT AWAY!");
        c->msg_t = 4.0f;
    }
    LOG("goblin: gone at %.0f %.0f (%s) after %.0f s of play", pd->a.pos.x, pd->a.pos.z, escaped ? "ran away" : "never found", G.clock);
    if (escaped && TESTENV("BRW_LOGGOBLIN")) LOG("goblin: ran %.0f, stood still %.1f s", G.ran, G.still);
    pd->active = 0, pd->goblin = 0;
    G.slot = -1;
    G.next = G.clock + (escaped ? G.every : GOBLIN_AGAIN); /* (not met yet: straight on to another place near him) */
}

static int roofed(const World *w, Vec3 p) { return world_raycast(w, v3_add(p, v3(0, 1.0f, 0)), v3_add(p, v3(0, 20.0f, 0))) < 0.99f; } /* indoors: a shop is a trap */

static void spawn(Play *p) {
    const World *w = p->w;
    Vec3 me = p->me;
    for (int i = 0; i < MAX_STREET; i++) /* not while an event boss is out (one thing at a time) */
        if (p->peds->p[i].active && PED_EVENT_FOE(&p->peds->p[i])) { G.next = G.clock + 20.0; return; }
    if (p->peds->hero_safe || p->cmb->dead_t > 0) { G.next = G.clock + 5.0; return; }
    if (world_dungeon(w, me) || fabsf(me.x + 1640.0f) > 1100.0f || fabsf(me.z) > 1100.0f) { G.next = G.clock + 30.0; return; }
    const char *near = plat_getenv("BRW_GOBLIN_NEAR"); /* test: this far in front of Redbeard */
    for (int tries = 0; tries < 40; tries++) { /* in front of him, in plain sight - then in sight to any side - then anywhere near */
        f32 an = near ? p->pl->hero.yaw : tries < 20 ? atan2f(-p->cam_fwd.z, p->cam_fwd.x) + play_rnd(-0.8f, 0.8f) : play_rnd(0.0f, 6.2831853f);
        f32 d = near ? (f32)atof(near) + (f32)tries : p->pl->in_car ? play_rnd(45.0f, 75.0f) : play_rnd(30.0f, 50.0f);
        Vec3 at = v3_add(me, v3(cosf(an) * d, 0, -sinf(an) * d));
        GroundHit g;
        if (!world_ground(w, at.x, at.z, me.y + 15.0f, &g) || fabsf(g.y - me.y) > (tries < 34 ? 8.0f : 15.0f) || g.y < w->sea_level + 0.5f || world_dungeon(w, v3(at.x, g.y, at.z))) continue;
        at.y = g.y + 0.2f;
        if (roofed(w, at)) continue;
        if (!near && tries < 34 && world_raycast(w, v3_add(me, v3(0, 4.0f, 0)), v3_add(at, v3(0, 2.0f, 0))) < 0.98f) continue;
        int s = peds_spawn_goblin(p->peds, at, an + 3.14159f);
        if (s < 0) break;
        G.slot = s, G.life = G.spark = G.ran = G.still = G.tick = 0, G.last = at, G.giggle = 7.0f;
        if (p->sfx->laugh[0]) snd_play(p->sfx->laugh[0], 1.0f, 1.6f, 0, 0); /* (a giggle - he's about) */
        combat_magic_size(p->cmb, v3_add(at, v3(0, 1.8f, 0)), 1.6f);
        LOG("goblin: a treasure goblin at %.0f %.1f %.0f (%.0f away) after %.0f s of play", at.x, at.y, at.z, d, G.clock);
        return;
    }
    G.next = G.clock + 5.0; /* nowhere fit: soon again */
}

void goblin_update(Play *p, f32 dt) {
    if (G.next <= 0) {
        const char *t = plat_getenv("BRW_GOBLIN"); /* test: the first after this many seconds */
        G.next = t ? MAX(0.05, atof(t)) : GOBLIN_FIRST;
        G.every = GOBLIN_EVERY;
    }
    G.clock += dt;
    if (G.slot >= 0) {
        Ped *pd = &p->peds->p[G.slot];
        if (!pd->active || !pd->goblin || pd->hp <= 0 || pd->state == PED_DEAD) { /* caught (the coins: peds.c) */
            if (pd->hp <= 0 || pd->state == PED_DEAD) {
                Combat *c = p->cmb;
                snprintf(c->msg, sizeof c->msg, "[GOLD][STAR] YOU CAUGHT THE GOLD GOBLIN!");
                c->msg_t = 4.0f;
                p->sfx->hurra_t = 3.0f;
                LOG("goblin: caught at %.0f %.0f after %.0f s of play", pd->a.pos.x, pd->a.pos.z, G.clock);
            }
            G.slot = -1;
            return;
        }
        G.life += dt;
        if (pd->goblin != 2) G.ran = G.still = 0, G.last = pd->a.pos, G.tick = 0;
        else if ((G.tick += dt) >= 0.5f) { /* (the log: how far he ran, how long he got nowhere) */
            f32 m = v3_dist_xz(pd->a.pos, G.last);
            G.ran += m, G.still += m < 5.0f ? G.tick : 0.0f, G.tick = 0, G.last = pd->a.pos;
        }
        if (TESTENV("BRW_LOGGOBLIN") && (int)(G.life / 0.5f) != (int)((G.life - dt) / 0.5f))
            LOG("goblin: at %.1f %.1f %.1f state %d t %.1f hp %d", pd->a.pos.x, pd->a.pos.y, pd->a.pos.z, pd->goblin, pd->gob_t, pd->hp);
        if ((G.spark -= dt) <= 0) { /* a glint of gold round him now and then */
            G.spark = 0.7f;
            combat_magic_size(p->cmb, v3_add(pd->a.pos, v3(play_rnd(-0.6f, 0.6f), 2.6f, play_rnd(-0.6f, 0.6f))), 0.35f);
        }
        if (pd->goblin == 2 && pd->gob_t < dt * 1.5f && p->sfx->laugh[1]) snd_play(p->sfx->laugh[1], 1.0f, 1.7f, 0, 0); /* (off he goes, cackling) */
        f32 dx = pd->a.pos.x - p->me.x, dz = pd->a.pos.z - p->me.z;
        if (pd->goblin == 2 && pd->gob_t >= GOBLIN_FLEE && pd->state == PED_WALK) gone(p, pd, 1);
        else if (pd->goblin == 1 && (G.life > GOBLIN_LONELY || dx * dx + dz * dz > GOBLIN_LOST * GOBLIN_LOST)) gone(p, pd, 0);
        else if (pd->goblin == 1 && (G.giggle -= dt) <= 0) { /* (a giggle now and then: from his side) */
            G.giggle = 7.0f;
            if (p->sfx->laugh[0]) snd_play(p->sfx->laugh[0], CLAMP(1.1f - sqrtf(dx * dx + dz * dz) / 110.0f, 0.2f, 1.0f), 1.6f, play_pan_of(p, pd->a.pos), 0);
        }
        return;
    }
    if (G.clock >= G.next) {
        G.next = G.clock + G.every;
        spawn(p); /* (once he has been met: G.every later; else gone() / spawn() try again soon) */
    }
}

/* ---- his way out ----
 * GOB_DIRS directions round him, one looked at each frame (cheap): how far he can run that way before a wall, the water or a
 * drop, and whether there is something low to jump over. He takes the best of: far, away from Redbeard, the way he already goes.
 * Not getting anywhere for a while (a yard, a shop): a jump, that direction is out for a couple of seconds, and for a while he
 * only cares about getting out of there - past Redbeard if need be. */
#define GOB_DIRS 12
#define GOB_STEP 5.0f
#define GOB_STEPS 4
#define GOB_HOP 3.2f     /* this high he can jump (GOB_JUMP: 4.2 at the top) */
#define GOB_DROP 9.0f
#define GOB_KNEE 1.1f
#define GOB_CRUMBS 24    /* where he has just been (one each 0.3 s): no use going back there */
static struct { f32 free[GOB_DIRS], bad[GOB_DIRS]; int scan, dir, ncrumb; f32 stuck_t, crumb_t, trap; Vec3 mark, crumb[GOB_CRUMBS]; } S;

static f32 look(const World *w, Vec3 from, f32 dx, f32 dz, int steps, f32 *hop) { /* free way in units; *hop: how far off a jump is (-1: none) */
    Vec3 at = from;
    int in = roofed(w, from);
    *hop = -1.0f;
    for (int k = 0; k < steps; k++) {
        Vec3 to = v3(at.x + dx * GOB_STEP, at.y, at.z + dz * GOB_STEP);
        GroundHit g;
        if (!world_ground(w, to.x, to.z, at.y + GOB_HOP + 0.4f, &g) || g.y < w->sea_level + 0.3f || g.y < at.y - GOB_DROP) return (f32)k * GOB_STEP;
        to.y = g.y;
        if (in) in = roofed(w, to); /* (on his way out) */
        else if (roofed(w, to)) return (f32)k * GOB_STEP;
        f32 r = 1.0f;
        for (int s = -1; s <= 1; s += 2) { /* (both his sides: the corners) */
            Vec3 o = v3(-dz * 0.7f * (f32)s, GOB_KNEE, dx * 0.7f * (f32)s);
            f32 q = world_raycast(w, v3_add(at, o), v3_add(to, o));
            if (q < r) r = q;
        }
        if (r < 0.98f) { /* something in the way: low enough to jump over? */
            f32 top = MAX(at.y, to.y) + GOB_HOP;
            Vec3 a0 = v3(at.x, top, at.z), b0 = v3(to.x, top, to.z);
            if (*hop >= 0 || world_raycast(w, v3_add(at, v3(0, GOB_KNEE, 0)), a0) < 0.98f || world_raycast(w, a0, b0) < 0.98f) return ((f32)k + r) * GOB_STEP;
            *hop = ((f32)k + r) * GOB_STEP;
        }
        at = to;
    }
    return (f32)steps * GOB_STEP;
}

int goblin_steer(const World *w, const Actor *a, Vec3 hero, f32 t, f32 dt, f32 *mx, f32 *mz) {
    const f32 da = 6.2831853f / GOB_DIRS;
    f32 hop, ax = a->pos.x - hero.x, az = a->pos.z - hero.z, d = sqrtf(ax * ax + az * az) + 1e-3f;
    ax /= d, az /= d;
    int first = t <= dt * 1.5f; /* off he goes: a look all the way round */
    if (first) {
        S.stuck_t = S.crumb_t = S.trap = 0, S.mark = a->pos, S.scan = S.ncrumb = 0, S.dir = -1;
        for (int i = 0; i < GOB_DIRS; i++) S.bad[i] = 0;
    }
    for (int n = first ? GOB_DIRS : a->on_ground ? 1 : 0; n > 0; n--) {
        f32 an = (f32)S.scan * da, f = look(w, a->pos, cosf(an), sinf(an), GOB_STEPS, &hop);
        S.free[S.scan] = hop >= 0 ? f * 0.85f : f; /* (a clear way rather than a jump) */
        S.scan = (S.scan + 1) % GOB_DIRS;
    }
    int jump = 0;
    if ((S.stuck_t += dt) > 0.6f) { /* has he got anywhere? */
        if (S.dir >= 0 && v3_dist2_xz(a->pos, S.mark) < 6.0f * 6.0f) S.bad[S.dir] = 2.0f, S.dir = -1, S.trap = 2.5f, jump = a->on_ground;
        S.stuck_t = 0, S.mark = a->pos;
    }
    if ((S.crumb_t -= dt) <= 0) S.crumb_t = 0.3f, S.crumb[S.ncrumb++ % GOB_CRUMBS] = a->pos;
    S.trap -= dt;
    f32 best = -1e9f, near = S.trap > 0 ? 0.15f : d < 12.0f ? 1.5f : 1.0f;
    int pick = 0;
    for (int i = 0; i < GOB_DIRS; i++) {
        f32 x = cosf((f32)i * da), z = sinf((f32)i * da);
        S.bad[i] -= dt;
        f32 s = S.free[i] / (GOB_STEP * GOB_STEPS) * 2.0f + (x * ax + z * az) * near;
        if (S.free[i] < 3.0f) s -= 2.0f;
        if (S.bad[i] > 0) s -= 3.0f;
        f32 r = CLAMP(S.free[i], 3.0f, 11.0f), px = a->pos.x + x * r, pz = a->pos.z + z * r;
        int been = 0;
        for (int k = 0; k < MIN(S.ncrumb, GOB_CRUMBS); k++) {
            f32 cx = S.crumb[k].x - px, cz = S.crumb[k].z - pz;
            been += cx * cx + cz * cz < 5.0f * 5.0f;
        }
        s -= 0.3f * (f32)MIN(been, 6);
        if (S.dir >= 0) s += 0.45f * cosf((f32)(i - S.dir) * da);
        if (s > best) best = s, pick = i;
    }
    S.dir = pick;
    f32 an = (f32)pick * da + sinf(t * 1.7f) * 0.12f;
    *mx = cosf(an), *mz = sinf(an);
    if (a->on_ground && !jump) {
        look(w, a->pos, *mx, *mz, 2, &hop);
        jump = hop >= 0 && hop < 7.5f;
    }
    return jump;
}

void goblin_draw(Play *p) { /* a golden light round him, breathing (with the glows, after the figures) */
    if (G.slot < 0) return;
    const Ped *pd = &p->peds->p[G.slot];
    if (!pd->active || !pd->goblin) return;
    f32 k = 1.0f + 0.12f * sinf(G.life * 5.0f);
    atmos_yglow(v3_add(pd->a.pos, v3(0, 2.0f, 0)), 6.0f * k, 0.8f, 200.0f);
    atmos_yglow(v3_add(pd->a.pos, v3(0, 2.0f, 0)), 3.4f * k, 1.0f, 160.0f);
}
