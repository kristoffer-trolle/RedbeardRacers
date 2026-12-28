/* Basil-Brine: the clock, numbers far away / a figure near, the fire ring, his voice, glow, beam and HUD bar (see brine.h) */
#include "brine.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include "speech.h"
#include "icons.h"
#include "atmos.h"
#include "shadow.h"
#include "giga.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define BRINE_NEAR BOSS_FIG  /* a figure within this of Redbeard */
#define BRINE_FAR BOSS_FIG_FAR   /* none beyond this */
#define BRINE_GLIDE 8.25f /* (20-12: + 10 %) */   /* far off (only numbers): his pace over the ground - a walk (brine_walk walks 7.5, runs 21.6) */
#define BRINE_SAY_R 110.0f
#define BRINE_BACK 200.0f  /* the next one is due and he is this far off: he wakes at the tower again (as Shadow Redbeard) */
#define RING_R 11.0f       /* the fire ring reaches this far */
#define RING_CHARGE 1.8f   /* the charge before it (arms up, shaking, the red glow on the ground growing: time to run) */
#define RING_GROW 0.35f    /* the ring rushes out ... */
#define RING_BURN 0.9f     /* ... and burns a moment more */
#define RING_DMG 0.3f      /* of Redbeard's health (19-12 (3): too hard - 0.4 -> 0.3) */
#define SWORD_DMG 0.2f     /* ... his sword (0.3 -> 0.2) */
#define SWORD_OUT 10.0f    /* his sword throws Redbeard up and away: ~9 away, ~4.5 up (actor.c gravity 45) */
#define SWORD_UP 20.0f
#define FLING_T 1.6f       /* (the longest a throw takes away his control - it ends when he lands) */
#define RING_FLAMES 24

static struct {
    int on, slot;          /* out there; his figure's ped slot (-1: he is only numbers) */
    double clock, next, every;
    Vec3 pos;              /* where he is (the figure's place while there is one) */
    int hp;
    f32 say_t, ring_cd, wake_t; /* (wake_t: his wake line is still to come - it may have to be read in first) */
    int ring;              /* 0 no fire ring, 1 charging, 2 burning */
    f32 ring_t;
    Vec3 ring_c;
    unsigned long long ring_hit; /* the people the ring has burnt already (one bit a ped) */
    int ring_hero, ch;
    Vec3 tower;
    int tower_ok;
    VoiceSet *say, *wake, *fire, *die;
} B = {.slot = -1, .ch = -1};


static int say(Play *p, VoiceSet *v, Vec3 at, f32 vol, int cut_in) { /* 1: said (0: no line in memory right now) */
    const Sound *s = v ? vb_pick(v, (u32)(p->now * 977.0) + (u32)p->frame) : NULL;
    if (s) speech_say(p->sfx, s, vol, 1.0f, play_pan_of(p, at), B.slot, cut_in);
    if (s && TESTENV("BRW_LOGBRINE")) LOG("brine: says a line (vol %.2f, cut in %d)", vol, cut_in);
    return s != NULL;
}

void brine_init(Arena *a) {
    (void)a;
    B.say = vb_set("voices_tts/brn_%d.bra", 6);
    B.wake = vb_set("voices_tts/brns_%d.bra", 2);
    B.fire = vb_set("voices_tts/brnf_%d.bra", 3);
    B.die = vb_set("voices_tts/brnd_%d.bra", 2);
    if (TESTENV("BRW_LOGBRINE")) LOG("brine: lines %d + %d + %d + %d", vb_count(B.say), vb_count(B.wake), vb_count(B.fire), vb_count(B.die));
}

/* the foot of Basil's black tower (gen/islets.c black_tower): his gang's 5 posts (group 18) stand on the platform round its middle
 * (their offsets average +3.6 in z); the ladder is on the -z side of the trunk (radius 7) - he wakes 4 out from it */
static int tower_spot(const World *w, Vec3 *out) {
    Vec3 s = v3(0, 0, 0);
    int n = 0;
    for (int i = 0; i < w->nposts; i++)
        if (w->posts[i].group == 18 && w->posts[i].role == POST_GANG && w->posts[i].pos.y > 60.0f) s = v3_add(s, w->posts[i].pos), n++;
    if (!n) return 0;
    s = v3_scale(s, 1.0f / (f32)n);
    Vec3 q = v3(s.x, 50.0f, s.z - 3.6f - 11.0f);
    GroundHit g;
    f32 th;
    if (world_ground(w, q.x, q.z, q.y, &g)) q.y = g.y;
    else if (world_terrain(w, q.x, q.z, &th, NULL)) q.y = th;
    else return 0;
    *out = q;
    return 1;
}

static void ring_stop(void) {
    if (B.ch >= 0) snd_stop(B.ch);
    B.ch = -1;
}

static void to_numbers(Play *p) { /* he went far away: the figure goes, his place and health are kept */
    if (B.slot >= 0) {
        Ped *pd = &p->peds->p[B.slot];
        if (pd->active && pd->shadow == 2) {
            B.pos = pd->a.pos, B.hp = MAX(1, pd->hp);
            pd->charge = 0;
            pd->active = 0;
        }
    }
    B.slot = -1;
    if (B.ring == 1) B.ring = 0, ring_stop();
    if (TESTENV("BRW_LOGBRINE")) LOG("brine: only numbers now at %.0f %.0f (hp %d)", B.pos.x, B.pos.z, B.hp);
}

static void start(Play *p) {
    Vec3 at;
    const char *near = plat_getenv("BRW_BRINE_NEAR"); /* test: right in front of Redbeard instead of at the tower */
    const char *spot = plat_getenv("BRW_BRINE_AT");   /* test: "x,z" */
    float sx, sz;
    if (spot && sscanf(spot, "%f,%f", &sx, &sz) == 2) {
        at = v3(sx, p->me.y + 10.0f, sz);
        at.y = play_ground_y(p->w, at);
    } else if (near) {
        f32 d = (f32)atof(near), y = p->pl->hero.yaw;
        at = v3_add(p->me, v3_scale(v3(cosf(y), 0, -sinf(y)), d > 0 ? d : 25.0f));
        at.y = p->me.y + 10.0f;
        at.y = play_ground_y(p->w, at);
    } else {
        if (!B.tower_ok) B.tower_ok = tower_spot(p->w, &B.tower);
        if (!B.tower_ok) { B.next = B.clock + 60.0; LOG("brine: no tower found"); return; }
        at = B.tower;
    }
    B.on = 1, B.slot = -1, B.pos = at;
    B.hp = plat_getenv("BRW_BRINE_HP") ? MAX(1, atoi(plat_getenv("BRW_BRINE_HP"))) : BRINE_HP; /* (test: less health) */
    B.say_t = 6.0f, B.ring_cd = 4.0f, B.ring = 0;
    Combat *c = p->cmb;
    snprintf(c->msg, sizeof c->msg, "[BAT][SKULL] BASIL-BRINE HAS WOKEN UP!");
    c->msg_t = 5.0f;
    B.wake_t = say(p, B.wake, p->me, 2.4f, 1) ? 0.0f : 5.0f; /* (wherever Redbeard is: the island hears it) */
    LOG("brine: Basil-Brine wakes at %.0f %.1f %.0f (%.0f away) after %.0f s of play", at.x, at.y, at.z, v3_dist_xz(at, p->me), B.clock);
}

static void beaten(Play *p, Vec3 at) {
    B.on = 0, B.slot = -1;
    if (B.ring == 1) B.ring = 0;
    ring_stop();
    Combat *c = p->cmb;
    snprintf(c->msg, sizeof c->msg, "[BAT][STAR] YOU DEFEATED BASIL-BRINE!");
    c->msg_t = 5.0f;
    p->sfx->hurra_t = 3.0f;
    LOG("brine: beaten at %.0f %.0f after %.0f s of play (the next at %.0f s)", at.x, at.z, B.clock, B.next);
}

void brine_fling(Play *p, Vec3 dir, f32 out, f32 up) {
    PlayerState *g = p->pl;
    if (g->in_car || g->swimming || p->cmb->dead_t > 0 || giga_active()) return;
    g->hero.on_ladder = 0;
    g->hero.vel = v3(dir.x * out, up, dir.z * out);
    g->hero.on_ground = 0;
    g->fling_t = FLING_T;
}

static Vec3 away(const Play *p, Vec3 from) { /* the way from `from` out to Redbeard, on the ground */
    Vec3 d = v3_sub(p->me, from);
    d.y = 0;
    f32 l = v3_len(d);
    if (l > 0.01f) return v3_scale(d, 1.0f / l);
    f32 y = p->pl->hero.yaw;
    return v3(-cosf(y), 0, sinf(y)); /* (right on top of him: backwards) */
}

void brine_strike(Play *p, Vec3 from) {
    Combat *c = p->cmb;
    Sfx *x = p->sfx;
    PlayerState *g = p->pl;
    snd_play(x->swish, 0.9f, 1.0f, play_pan_of(p, from), 0);
    if (TESTENV("BRW_LOGBRINE")) LOG("brine: a blow at frame %d at %.1f %.1f %.1f (%.1f away, safe %.1f, in car %d)", p->frame, p->me.x, p->me.y, p->me.z, v3_dist_xz(from, p->me), c->safe_t, g->in_car);
    if (c->safe_t > 0 || c->in_menu) return;
    Vec3 dir = away(p, from);
    if (g->in_car) { /* the car: a dent and a jump */
        c->car_hp -= 1.0f, c->car_hurt_t = 0.3f;
        g->car.vy = 14.0f, g->car.on_ground = 0, g->car.speed *= 0.4f;
        snd_play(x->punch, 1.0f, 0.6f, 0, 0);
        combat_kick(c, 0.5f, 0.7f, 0.25f);
        return;
    }
    if (giga_active()) { snd_play(x->punch, 0.6f, 1.3f, 0, 0); return; } /* (GIGA-Redbeard: only a bonk) */
    combat_damage(c, SWORD_DMG * combat_max_hp(c));
    brine_fling(p, dir, SWORD_OUT, SWORD_UP);
    snd_play(x->punch, 1.0f, 0.75f, 0, 0);
    combat_kick(c, 0.5f, 0.7f, 0.25f);
}

void brine_voice(Play *p, int ped, Vec3 at, int dying) {
    Sfx *x = p->sfx;
    f32 dl = v3_dist_xz(at, p->me);
    if (dl > BRINE_SAY_R) return;
    if (dying) { say(p, B.die, at, 3.6f, 1); return; }
    if (x->nvoice) snd_play(x->voice[(p->frame + ped) % x->nvoice], 2.6f * powf(1.0f - dl / BRINE_SAY_R, 1.2f), 0.55f, play_pan_of(p, at), 0); /* ("av", deep) */
}

static void ring_burst(Play *p) {
    Sfx *x = p->sfx;
    ring_stop();
    B.ring = 2, B.ring_t = 0, B.ring_hit = 0, B.ring_hero = 0;
    f32 d = v3_dist_xz(B.ring_c, p->me), near = CLAMP(1.0f - d / 160.0f, 0.0f, 1.0f);
    if (x->boom) snd_play(x->boom, 0.9f * near, 0.7f, play_pan_of(p, B.ring_c), 0);
    if (x->burn) snd_play(x->burn, 1.3f * near, 0.8f, play_pan_of(p, B.ring_c), 0);
    if (d < 30.0f) combat_kick(p->cmb, 0.4f, 0.5f, 0.3f);
    Traffic *tr = p->traffic;
    for (int k = 0; k < tr->n; k++) /* the cars in it catch it too (traffic 1 health: they burn) */
        if (tr->cars[k].active && tr->cars[k].hp > 0 && v3_dist_xz(tr->cars[k].pos, B.ring_c) < RING_R && fabsf(tr->cars[k].pos.y - B.ring_c.y) < 5.0f) tr->cars[k].hp--;
    LOG("brine: fire ring at frame %d at %.0f %.1f %.0f (Redbeard %.1f away)", p->frame, B.ring_c.x, B.ring_c.y, B.ring_c.z, d);
}

static void ring_update(Play *p, Ped *pd, f32 dt) {
    Vec3 me = p->me;
    if (B.ring == 0) {
        if (!pd) return;
        B.ring_cd -= dt;
        f32 d = v3_dist_xz(pd->a.pos, me);
        if (B.ring_cd <= 0 && pd->state == PED_WALK && d < RING_R * 0.75f && fabsf(me.y - pd->a.pos.y) < 5.0f && !p->peds->hero_safe && !pd->pal &&
            !TESTENV("BRW_BRINE_NORING")) {
            B.ring = 1, B.ring_t = 0, B.ring_c = pd->a.pos;
            pd->charge = 1;
            say(p, B.fire, pd->a.pos, 3.6f, 1); /* (the warning: "fire!") */
            if (p->sfx->burn) B.ch = snd_play(p->sfx->burn, 0.3f, 0.5f, play_pan_of(p, pd->a.pos), 1);
            if (TESTENV("BRW_LOGBRINE")) LOG("brine: charging the fire ring at frame %d (Redbeard %.1f away)", p->frame, d);
        }
        return;
    }
    if (B.ring == 1) {
        if (!pd || pd->state != PED_WALK) { /* knocked over / gone: no ring */
            if (pd) pd->charge = 0;
            B.ring = 0, B.ring_cd = 3.0f;
            ring_stop();
            if (TESTENV("BRW_LOGBRINE")) LOG("brine: the charge was broken");
            return;
        }
        B.ring_t += dt;
        B.ring_c = pd->a.pos;
        f32 k = CLAMP(B.ring_t / RING_CHARGE, 0.0f, 1.0f);
        if (B.ch >= 0) snd_set(B.ch, 0.3f + 1.0f * k, 0.5f + 0.8f * k, play_pan_of(p, B.ring_c)); /* (the fire roars up) */
        if (B.ring_t >= RING_CHARGE) {
            pd->charge = 0;
            ring_burst(p);
        }
        return;
    }
    /* burning: the ring rushes out - whoever it reaches burns (once) */
    B.ring_t += dt;
    f32 r = RING_R * CLAMP(B.ring_t / RING_GROW, 0.15f, 1.0f);
    Peds *ps = p->peds;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *q = &ps->p[i];
        if (!q->active || q->state != PED_WALK || i == B.slot || (B.ring_hit >> i & 1ull)) continue;
        if (v3_dist_xz(q->a.pos, B.ring_c) < r && fabsf(q->a.pos.y - B.ring_c.y) < 4.0f) {
            B.ring_hit |= 1ull << i;
            peds_ignite(ps, i); /* (Shadow Redbeard: only a hit; Skuddi, the radio host: nothing) */
        }
    }
    if (!B.ring_hero && v3_dist_xz(me, B.ring_c) < r + 0.6f && fabsf(me.y - B.ring_c.y) < 4.0f) {
        Combat *c = p->cmb;
        B.ring_hero = 1;
        if (TESTENV("BRW_LOGBRINE")) LOG("brine: the fire ring caught Redbeard (hp %.1f, safe %.1f, in car %d)", c->hp, c->safe_t, p->pl->in_car);
        if (c->safe_t <= 0 && !c->in_menu && !giga_active()) {
            if (p->pl->in_car) c->car_hp -= 1.5f, c->car_hurt_t = 0.3f;
            else {
                combat_damage(c, RING_DMG * combat_max_hp(c));
                brine_fling(p, away(p, B.ring_c), 7.0f, 13.0f); /* (blown out of the fire) */
            }
            if (p->sfx->nslm) snd_play(p->sfx->slm[p->frame % p->sfx->nslm], 1.2f, 1.0f, 0, 0); /* ("AAARGH!") */
        }
    }
    if (B.ring_t > RING_GROW + RING_BURN) B.ring = 0, B.ring_cd = play_rnd(11.0f, 15.0f); /* (21-12: too fast - was 8-12 s) */
}

void brine_update(Play *p, f32 dt) {
    if (B.next <= 0) {
        const char *t = plat_getenv("BRW_BRINE"); /* test: the first one after this many seconds */
        B.next = t ? MAX(0.05, atof(t)) : BRINE_FIRST;
        B.every = plat_getenv("BRW_BRINE_EVERY") ? MAX(1.0, atof(plat_getenv("BRW_BRINE_EVERY"))) : BRINE_EVERY; /* (test) */
    }
    B.clock += dt;
    Peds *ps = p->peds;
    Vec3 me = p->me;
    Ped *pd = NULL;
    if (B.slot >= 0) { /* his figure: where he is, his health - or he is down */
        Ped *q = &ps->p[B.slot];
        if (q->active && q->shadow == 2 && q->hp > 0) pd = q, B.pos = q->a.pos, B.hp = q->hp;
        else if (q->shadow == 2 && q->hp <= 0) beaten(p, q->a.pos);
        else B.slot = -1; /* (the slot went - should not happen: a figure again below) */
    }
    if (B.clock >= B.next) {
        B.next += B.every;
        if (!B.on) start(p);
        else if (v3_dist_xz(B.pos, me) > BRINE_BACK) { /* still out there, far off (stuck somewhere?): he wakes at the tower again */
            to_numbers(p);
            pd = NULL;
            if (!B.tower_ok) B.tower_ok = tower_spot(p->w, &B.tower);
            if (B.tower_ok) B.pos = B.tower, B.hp = BRINE_HP;
            LOG("brine: the old one is far off - wakes at the tower again");
        }
    }
    if (!B.on) {
        if (B.ring) ring_update(p, NULL, dt); /* (a ring that was burning burns out) */
        return;
    }
    /* his lines: the voice bank's pool is full of everybody's ready lines - while he is out his get room first */
    vb_urgent(B.wake_t > 0 ? B.wake : B.say), vb_urgent(B.fire), vb_urgent(B.die), vb_urgent(B.say);
    if (B.wake_t > 0 && ((B.wake_t -= dt) <= 0 || say(p, B.wake, me, 2.4f, 1))) B.wake_t = 0; /* (late, but said) */
    f32 dxz = v3_dist_xz(B.pos, me), dy = fabsf(B.pos.y - me.y);
    if (B.slot < 0) {
        if (dxz < BRINE_NEAR && dy < 60.0f) { /* near: a figure */
            Vec3 q = B.pos;
            q.y = play_ground_y(p->w, q) + 0.3f;
            B.slot = peds_spawn_brine(ps, q, atan2f(-(me.z - q.z), me.x - q.x), B.hp);
            if (B.slot >= 0) {
                pd = &ps->p[B.slot];
                B.ring_cd = MAX(B.ring_cd, 4.0f);
                if (TESTENV("BRW_LOGBRINE")) LOG("brine: a figure at %.0f %.1f %.0f (slot %d, hp %d, %.0f away)", q.x, q.y, q.z, B.slot, B.hp, dxz);
            }
        } else if (dxz > 2.0f) { /* far: he glides along the ground straight at him (nobody sees it) */
            B.pos.x += (me.x - B.pos.x) / dxz * BRINE_GLIDE * dt;
            B.pos.z += (me.z - B.pos.z) / dxz * BRINE_GLIDE * dt;
            B.pos.y = play_ground_y(p->w, B.pos);
        }
    } else if (dxz > BRINE_FAR || dy > 90.0f) {
        to_numbers(p);
        pd = NULL;
    }
    ring_update(p, pd, dt);
    static int lg;
    if (TESTENV("BRW_LOGBRINE") && (++lg % 60 == 0 || atoi(TESTENV("BRW_LOGBRINE")) > 1)) /* (2: every frame) */
        LOG("brine: at %.1f %.1f %.1f, %.1f from him, hp %d, figure %d, ring %d%s", B.pos.x, B.pos.y, B.pos.z, dxz, B.hp, B.slot, B.ring,
            pd && pd->running ? " (running)" : "");
    if (pd && (B.say_t -= dt) <= 0) { /* he talks - slow and creepy */
        B.say_t = play_rnd(7.0f, 12.0f);
        if (B.ring || dxz > BRINE_SAY_R || pd->state != PED_WALK) ;
        else if (!speech_free(p->sfx)) B.say_t = 1.0f; /* (someone is talking: soon) */
        else say(p, B.say, pd->a.pos, 3.6f * powf(MAX(0.25f, 1.0f - dxz / BRINE_SAY_R), 1.2f), 0);
    }
}

int brine_say_waiting(Play *p, Vec3 at, f32 vol) {
    B.say_t = play_rnd(9.0f, 14.0f);
    if (B.say) vb_urgent(B.say);
    return say(p, B.say, at, vol, 1);
}

void brine_draw(const Play *p) {
    if (B.ring == 1 && B.slot >= 0) { /* charging: little flames all round the edge of where it will reach, fire in his hands */
        const Ped *pd = &p->peds->p[B.slot];
        f32 k = CLAMP(B.ring_t / RING_CHARGE, 0.0f, 1.0f), t = (f32)p->now;
        for (int j = 0; j < RING_FLAMES; j++) {
            f32 an = 6.2831853f * j / RING_FLAMES + t * 0.6f, fl = (0.25f + 0.5f * k) * (0.8f + 0.3f * sinf(t * 19.0f + j * 2.3f));
            Vec3 q = v3(B.ring_c.x + cosf(an) * RING_R, 0, B.ring_c.z + sinf(an) * RING_R);
            q.y = play_ground_y(p->w, v3(q.x, B.ring_c.y + 2.0f, q.z)) + 0.3f + fl * 0.5f;
            combat_fireball(q, fl);
        }
        for (int s = 0; s < 2; s++) combat_fireball(actor_hand_s(&pd->a, s), (0.35f + 0.6f * k) * (0.85f + 0.25f * sinf(t * 23.0f + s * 3.0f)));
    } else if (B.ring == 2) { /* burning: the ring rushes out, big flames, then dies down */
        f32 grow = CLAMP(B.ring_t / RING_GROW, 0.15f, 1.0f), r = RING_R * grow, t = (f32)p->now;
        f32 fade = B.ring_t < RING_GROW ? 1.0f : CLAMP(1.0f - (B.ring_t - RING_GROW) / RING_BURN, 0.0f, 1.0f);
        for (int j = 0; j < RING_FLAMES; j++) {
            f32 an = 6.2831853f * j / RING_FLAMES, fl = (0.9f + 0.8f * grow) * fade * (0.85f + 0.3f * sinf(t * 17.0f + j * 1.9f));
            Vec3 q = v3(B.ring_c.x + cosf(an) * r, B.ring_c.y + 0.6f + fl * 0.6f, B.ring_c.z + sinf(an) * r);
            combat_fireball(q, fl);
        }
    }
}

void brine_glow(const Play *p) {
    if (B.on) shadow_beam_at(p, B.slot >= 0 ? p->peds->p[B.slot].a.pos : B.pos, 1); /* (purple: seen from far off) */
    Vec3 eye[2];
    if (B.on && B.slot >= 0 && peds_brine_eyes(p->peds, B.slot, eye)) /* two glowing eyes - red with a hot core */
        for (int s = 0; s < 2; s++) {
            if (s == 0 && TESTENV("BRW_LOGBRINE") && atoi(TESTENV("BRW_LOGBRINE")) > 1) {
                Vec3 fp = p->peds->p[B.slot].a.pos;
                LOG("brine: eyes %.2f %.2f %.2f / %.2f %.2f %.2f (feet %.2f %.2f %.2f)", eye[0].x, eye[0].y, eye[0].z, eye[1].x, eye[1].y, eye[1].z, fp.x, fp.y, fp.z);
            }
            atmos_rglow(eye[s], 0.38f, 1.0f, 160.0f);
            atmos_oglow(eye[s], 0.17f, 1.0f, 160.0f);
        }
    if (B.ring == 1) { /* the red glow on the ground: how far the fire will reach (grows, pulses faster and faster) */
        f32 k = CLAMP(B.ring_t / RING_CHARGE, 0.0f, 1.0f), pulse = 0.85f + 0.15f * sinf((f32)p->now * (8.0f + 20.0f * k));
        atmos_rpool(B.ring_c, RING_R * (0.5f + 0.6f * k) * pulse);
        atmos_oglow(v3_add(B.ring_c, v3(0, 3.0f, 0)), (2.5f + 4.0f * k) * pulse, 0.4f + 0.6f * k, 220.0f);
    } else if (B.ring == 2) {
        f32 fade = B.ring_t < RING_GROW ? 1.0f : CLAMP(1.0f - (B.ring_t - RING_GROW) / RING_BURN, 0.0f, 1.0f);
        atmos_oglow(v3_add(B.ring_c, v3(0, 2.0f, 0)), RING_R * 1.1f, fade, 300.0f);
        atmos_rpool(B.ring_c, RING_R * 1.15f * fade);
    }
}

void brine_hud(const Play *p, int sw, int sh, f32 sc) {
    if (!B.on || (B.slot < 0 && !giga_active())) return;
    Vec3 d = v3_sub(B.pos, p->me);
    if (d.x * d.x + d.z * d.z > giga_far(90.0f) * giga_far(90.0f) || fabsf(d.y) > giga_far(30.0f)) return;
    f32 bw = MIN(sw * 0.4f, 200.0f * sc), bh = 6.0f * sc, x = (sw - bw) * 0.5f, y = 34.0f * sc; /* (under Shadow Redbeard's red bar) */
    f32 k = CLAMP((f32)B.hp / (f32)BRINE_HP, 0.0f, 1.0f);
    icon_text_draw("[BAT]", x - 14.0f * sc, y - 2.0f * sc, sc, 0xffffffff);
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, 0x9a40d0ff);
    if (B.ring == 1 && v3_dist_xz(B.ring_c, p->me) < RING_R + 10.0f && ((int)(p->now * 6.0) & 1)) { /* the fire is coming: big, blinking */
        const char *t = "[FIRE][WARN][FIRE]";
        f32 s2 = sc * 2.5f;
        icon_text_draw(t, (sw - icon_text_width(t, s2)) * 0.5f, sh * 0.28f, s2, 0xffffffff);
    }
}

int brine_where(Vec3 *at) {
    if (!B.on) return 0;
    *at = B.pos;
    return 1;
}
