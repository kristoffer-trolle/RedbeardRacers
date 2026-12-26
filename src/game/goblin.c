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

static struct { double clock, next, every; int slot; f32 life, spark, giggle; } G = {.slot = -1};

static void gone(Play *p, Ped *pd, int escaped) {
    Combat *c = p->cmb;
    combat_magic_size(c, v3_add(pd->a.pos, v3(0, 1.8f, 0)), 2.4f);
    if (p->sfx->magic) snd_play(p->sfx->magic, 0.9f, 1.3f, 0, 0);
    if (escaped) {
        snprintf(c->msg, sizeof c->msg, "[GOLD][X] THE GOLD GOBLIN GOT AWAY!");
        c->msg_t = 4.0f;
    }
    LOG("goblin: gone at %.0f %.0f (%s) after %.0f s of play", pd->a.pos.x, pd->a.pos.z, escaped ? "ran away" : "never found", G.clock);
    pd->active = 0, pd->goblin = 0;
    G.slot = -1;
    G.next = G.clock + (escaped ? G.every : GOBLIN_AGAIN); /* (not met yet: straight on to another place near him) */
}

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
        f32 d = near ? (f32)atof(near) : p->pl->in_car ? play_rnd(45.0f, 75.0f) : play_rnd(30.0f, 50.0f);
        Vec3 at = v3_add(me, v3(cosf(an) * d, 0, -sinf(an) * d));
        GroundHit g;
        if (!world_ground(w, at.x, at.z, me.y + 15.0f, &g) || fabsf(g.y - me.y) > (tries < 34 ? 8.0f : 15.0f) || g.y < w->sea_level + 0.5f || world_dungeon(w, v3(at.x, g.y, at.z))) continue;
        at.y = g.y + 0.2f;
        if (!near && tries < 34 && world_raycast(w, v3_add(me, v3(0, 4.0f, 0)), v3_add(at, v3(0, 2.0f, 0))) < 0.98f) continue;
        int s = peds_spawn_goblin(p->peds, at, an + 3.14159f);
        if (s < 0) break;
        G.slot = s, G.life = 0, G.spark = 0, G.giggle = 7.0f;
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

void goblin_draw(Play *p) { /* a golden light round him, breathing (with the glows, after the figures) */
    if (G.slot < 0) return;
    const Ped *pd = &p->peds->p[G.slot];
    if (!pd->active || !pd->goblin) return;
    f32 k = 1.0f + 0.12f * sinf(G.life * 5.0f);
    atmos_yglow(v3_add(pd->a.pos, v3(0, 2.0f, 0)), 6.0f * k, 0.8f, 200.0f);
    atmos_yglow(v3_add(pd->a.pos, v3(0, 2.0f, 0)), 3.4f * k, 1.0f, 160.0f);
}
