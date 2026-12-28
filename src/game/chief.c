/* the islanders' chief: the clock, numbers far away / a figure near, his lightning, glow, beam and HUD bar (see chief.h) */
#include "chief.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include "icons.h"
#include "atmos.h"
#include "shadow.h"
#include "giga.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHIEF_NEAR BOSS_FIG  /* a figure within this of Redbeard */
#define CHIEF_FAR BOSS_FIG_FAR   /* none beyond this */
#define CHIEF_GLIDE 7.15f /* (20-12: + 10 %) */   /* far off (only numbers): his pace over the ground */
#define CHIEF_BACK 220.0f  /* the next one is due and he is this far off: he sets off from the camp again */
#define BOLT_DMG 4.8f      /* a little more than a pistol shot (0.1 of his health and 0.65 healed away again between the bolts) */
#define BOLT_CAR 1.2f      /* ... on his car */
#define BOLT_HIT 0.8f      /* the chance a bolt with a clear way hits */
#define BOLT_T 0.35f       /* a bolt shines this long */
#define NBOLT 4

static struct {
    int on, slot, hp;
    double clock, next, every;
    Vec3 pos;
    struct { Vec3 a, b; f32 t; u32 seed; } bolt[NBOLT];
} C = {.slot = -1};


static void to_numbers(Play *p) {
    if (C.slot >= 0) {
        Ped *pd = &p->peds->p[C.slot];
        if (pd->active && pd->shadow == 3) {
            C.pos = pd->a.pos, C.hp = MAX(1, pd->hp);
            pd->charge = 0;
            pd->active = 0;
        }
    }
    C.slot = -1;
}

static void start(Play *p) {
    const World *w = p->w;
    Vec3 at;
    const char *near = plat_getenv("BRW_CHIEF_NEAR"); /* test: this far in front of Redbeard */
    const char *spot = plat_getenv("BRW_CHIEF_AT"); /* test: "x,z" */
    float sx, sz;
    if (spot && sscanf(spot, "%f,%f", &sx, &sz) == 2) at = v3(sx, p->me.y + 10.0f, sz);
    else if (near) {
        f32 y = p->pl->hero.yaw, d = (f32)atof(near);
        at = v3_add(p->me, v3_scale(v3(cosf(y), 0, -sinf(y)), d > 0 ? d : 30.0f));
        at.y = p->me.y + 10.0f;
    } else if (w->chief_on) at = v3_add(w->chief_c, v3(0, 6.0f, 0));
    else { C.next = C.clock + 60.0; LOG("chief: no camp"); return; }
    at.y = play_ground_y(w, at);
    C.on = 1, C.slot = -1, C.pos = at, C.hp = CHIEF_HP;
    Combat *c = p->cmb;
    snprintf(c->msg, sizeof c->msg, "[BOLT][SKULL] THE ISLANDERS' CHIEF IS COMING!");
    c->msg_t = 5.0f;
    if (p->sfx->magic) snd_play(p->sfx->magic, 1.0f, 0.7f, 0, 0);
    LOG("chief: the islanders' chief sets off at %.0f %.1f %.0f (%.0f away) after %.0f s of play", at.x, at.y, at.z, v3_dist_xz(at, p->me), C.clock);
}

static void beaten(Play *p, Vec3 at) {
    C.on = 0, C.slot = -1;
    Combat *c = p->cmb;
    snprintf(c->msg, sizeof c->msg, "[BOLT][STAR] YOU DEFEATED THE CHIEF!");
    c->msg_t = 5.0f;
    p->sfx->hurra_t = 3.0f;
    LOG("chief: beaten at %.0f %.0f after %.0f s of play", at.x, at.z, C.clock);
}

void chief_bolt(Play *p, Vec3 from, Vec3 to, int at_hero) {
    Combat *c = p->cmb;
    Sfx *x = p->sfx;
    int hit = 0;
    if (at_hero) {
        hit = world_raycast(p->w, from, to) >= 0.98f && play_rnd(0.0f, 1.0f) < BOLT_HIT && c->safe_t <= 0 && !c->in_menu && !giga_active();
        if (!hit) to = v3_add(to, v3(play_rnd(-3.0f, 3.0f), play_rnd(-1.5f, 0.5f), play_rnd(-3.0f, 3.0f))); /* (beside him) */
    }
    int k = 0;
    for (int i = 1; i < NBOLT; i++) if (C.bolt[i].t < C.bolt[k].t) k = i;
    C.bolt[k].a = from, C.bolt[k].b = to, C.bolt[k].t = BOLT_T, C.bolt[k].seed = (u32)p->frame * 2654435761u;
    if (TESTENV("BRW_LOGCHIEF")) LOG("chief: a bolt at frame %d (at Redbeard %d, hit %d)", p->frame, at_hero, hit);
    f32 near = CLAMP(1.0f - v3_dist_xz(from, p->me) / 150.0f, 0.15f, 1.0f);
    if (x->beam) snd_play(x->beam, 1.0f * near, 1.6f, play_pan_of(p, from), 0);
    if (x->boom) snd_play(x->boom, 0.35f * near, 1.8f, play_pan_of(p, to), 0);
    if (!hit) return;
    if (p->pl->in_car) c->car_hp -= BOLT_CAR, c->car_hurt_t = 0.3f;
    else combat_damage(c, BOLT_DMG);
    combat_kick(c, 0.3f, 0.5f, 0.2f);
    if (x->bullet_hit) snd_play(x->bullet_hit, 0.7f, 0.8f, 0, 0);
    if (TESTENV("BRW_LOGCHIEF")) LOG("chief: a bolt hit Redbeard (hp %.1f)", c->hp);
}

void chief_update(Play *p, f32 dt) {
    if (C.next <= 0) {
        const char *t = plat_getenv("BRW_CHIEF"); /* test: the first one after this many seconds */
        C.next = t ? MAX(0.05, atof(t)) : CHIEF_FIRST;
        C.every = plat_getenv("BRW_CHIEF_EVERY") ? MAX(1.0, atof(plat_getenv("BRW_CHIEF_EVERY"))) : CHIEF_EVERY;
    }
    C.clock += dt;
    for (int i = 0; i < NBOLT; i++) C.bolt[i].t = MAX(0.0f, C.bolt[i].t - dt);
    Peds *ps = p->peds;
    Vec3 me = p->me;
    if (C.slot >= 0) {
        Ped *q = &ps->p[C.slot];
        if (q->active && q->shadow == 3 && q->hp > 0) C.pos = q->a.pos, C.hp = q->hp;
        else if (q->shadow == 3 && q->hp <= 0) beaten(p, q->a.pos);
        else C.slot = -1;
    }
    if (C.clock >= C.next) {
        C.next += C.every;
        if (!C.on) start(p);
        else if (v3_dist_xz(C.pos, me) > CHIEF_BACK) { /* still far off (stuck?): from the camp again */
            to_numbers(p);
            if (p->w->chief_on) C.pos = p->w->chief_c, C.hp = CHIEF_HP;
        }
    }
    if (!C.on) return;
    f32 dxz = v3_dist_xz(C.pos, me), dy = fabsf(C.pos.y - me.y);
    if (C.slot < 0) {
        if (dxz < CHIEF_NEAR && dy < 60.0f) {
            Vec3 q = C.pos;
            q.y = play_ground_y(p->w, q) + 0.3f;
            C.slot = peds_spawn_chief(ps, q, atan2f(-(me.z - q.z), me.x - q.x), C.hp);
            if (C.slot >= 0 && TESTENV("BRW_LOGCHIEF")) LOG("chief: a figure at %.0f %.1f %.0f (slot %d, %.0f away)", q.x, q.y, q.z, C.slot, dxz);
        } else if (dxz > 2.0f) {
            C.pos.x += (me.x - C.pos.x) / dxz * CHIEF_GLIDE * dt;
            C.pos.z += (me.z - C.pos.z) / dxz * CHIEF_GLIDE * dt;
            C.pos.y = play_ground_y(p->w, C.pos);
        }
    } else if (dxz > CHIEF_FAR || dy > 90.0f) to_numbers(p);
    static int lg;
    if (TESTENV("BRW_LOGCHIEF") && ++lg % 60 == 0) LOG("chief: at %.1f %.1f %.1f, %.1f from him, hp %d, figure %d", C.pos.x, C.pos.y, C.pos.z, dxz, C.hp, C.slot);
}

void chief_glow(const Play *p) {
    for (int i = 0; i < NBOLT; i++) { /* the lightning: a jagged yellow line, thick and bright, dying fast */
        if (C.bolt[i].t <= 0) continue;
        f32 k = C.bolt[i].t / BOLT_T;
        Vec3 a = C.bolt[i].a, b = C.bolt[i].b, prev = a;
        u32 r = C.bolt[i].seed ^ (u32)(p->now * 30.0); /* (it flickers) */
        const int N = 7;
        for (int s = 1; s <= N; s++) {
            Vec3 q = v3_add(a, v3_scale(v3_sub(b, a), (f32)s / N));
            if (s < N) {
                r = r * 1664525u + 1013904223u;
                q.x += ((f32)((r >> 8) & 255) / 255.0f - 0.5f) * 2.2f;
                q.y += ((f32)((r >> 16) & 255) / 255.0f - 0.5f) * 2.2f;
                q.z += ((f32)((r >> 24) & 255) / 255.0f - 0.5f) * 2.2f;
            }
            atmos_yglow_line(prev, q, 0.55f, k, 300.0f);
            prev = q;
        }
        atmos_yglow(b, 2.2f * k, k, 300.0f);
    }
    if (!C.on) return;
    Vec3 at = C.slot >= 0 ? p->peds->p[C.slot].a.pos : C.pos;
    shadow_beam_at(p, at, 2); /* (yellow: seen from far off) */
    if (C.slot < 0) return;
    const Ped *pd = &p->peds->p[C.slot];
    f32 pulse = 0.85f + 0.15f * sinf((f32)p->now * 3.0f);
    atmos_yglow(v3_add(pd->a.pos, v3(0, 2.6f, 0)), 5.0f * pulse, 0.7f, 220.0f); /* the yellow glow round him */
    if (pd->charge) /* the lightning gathering in his raised hands */
        for (int s = 0; s < 2; s++) atmos_yglow(actor_hand_s(&pd->a, s), (0.9f + 0.4f * sinf((f32)p->now * 31.0f + s * 2.0f)), 1.0f, 200.0f);
}

void chief_hud(const Play *p, int sw, int sh, f32 sc) {
    (void)sh;
    if (!C.on || (C.slot < 0 && !giga_active())) return;
    Vec3 d = v3_sub(C.pos, p->me);
    if (d.x * d.x + d.z * d.z > giga_far(90.0f) * giga_far(90.0f) || fabsf(d.y) > giga_far(30.0f)) return;
    f32 bw = MIN(sw * 0.4f, 200.0f * sc), bh = 6.0f * sc, x = (sw - bw) * 0.5f, y = 46.0f * sc; /* (under Basil-Brine's bar) */
    f32 k = CLAMP((f32)C.hp / (f32)CHIEF_HP, 0.0f, 1.0f);
    icon_text_draw("[BOLT]", x - 14.0f * sc, y - 2.0f * sc, sc, 0xffffffff);
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, 0xF2D020ff);
}

int chief_where(Vec3 *at) {
    if (!C.on) return 0;
    *at = C.pos;
    return 1;
}
