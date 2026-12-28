/* The taco stand - see taco.h */
#include "taco.h"
#include "combat.h"
#include "speech.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../platform/platform.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(__3DS__) && !defined(BRW_N3DS)
#define NQUEUE 3
#else
#define NQUEUE 5
#endif
#define STEP 2.5f       /* between two in the queue */
#define SERVE_T 2.2f
#define EAT_T 3.0f
#define SEE 60.0f       /* people this near may come over */
#define HI_EVERY 30.0f
#define FART_EVERY play_rnd(3.7f, 4.3f)

static Model *g_taco;
static Sound *g_fart;
static VoiceSet *g_hi, *g_thanks, *g_hot;
static struct {
    StandQ q;
    f32 hero_t, hero_f, hero_eat, hi, talk;
    int first;                     /* the first flame since he ate: he says something */
    struct { int who; f32 t; } fl[6]; /* flames just now (who: ped index, -1 = Redbeard; t <= 0: free) */
} T;

void taco_init(Arena *a, const char *root) {
    g_fart = snd_load(a, root, "sfx/taco_fart.bra");
    T.q = (StandQ){.name = "taco"}, T.hero_t = T.hero_f = T.hero_eat = T.hi = T.talk = 0, T.first = 0;
    for (int k = 0; k < 6; k++) T.fl[k].t = 0;
    g_hi = vb_set("voices_tts/tac_%d.bra", 2);
    g_thanks = vb_set("voices_tts/tacy_%d.bra", 1);
    g_hot = vb_set("voices_tts/tach_%d.bra", 3);
    if (g_taco) return;
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 1.0f)) return;
    for (int k = 0; k < 6; k++) { /* a folded shell, round side down, filled */
        f32 x0 = -0.5f + k / 6.0f, x1 = x0 + 1.0f / 6.0f, xm = (x0 + x1) * 0.5f, y = 0.5f - sqrtf(MAX(0.0f, 0.25f - xm * xm));
        static const u32 fill[3] = {0x4b9f4a, 0xC91A09, 0xF2CD37};
        for (int s = -1; s <= 1; s += 2) mb_box(&mb, v3(x0, y, s > 0 ? 0.1f : -0.17f), v3(x1, 0.5f, s > 0 ? 0.17f : -0.1f), 0xE8B040);
        mb_box(&mb, v3(x0, y + 0.03f, -0.1f), v3(x1, 0.5f + 0.08f + 0.04f * (k & 1), 0.1f), fill[k % 3]);
    }
    g_taco = mb_finish(&mb, "taco");
}

int taco_near(const World *w, Vec3 p) { return w->taco_on && v3_dist2_xz(w->taco_p, p) < 4.0f * 4.0f && fabsf(w->taco_p.y - p.y) < 4.0f; }

static void say(Play *p, VoiceSet *v, Vec3 at, int ped, int cut) {
    const Sound *s = v ? vb_pick(v, (u32)(p->now * 977.0) + (u32)p->frame) : NULL;
    f32 d = sqrtf(v3_dist2_xz(at, p->me));
    if (s && d < 45.0f) speech_say(p->sfx, s, 1.9f * (1.0f - d / 50.0f), 1.0f, ped >= 0 ? play_pan_of(p, at) : 0, ped, cut);
}

int taco_buy(Play *p) {
    Combat *c = p->cmb;
    if (T.hero_eat > 0) return 0;
    T.hero_eat = EAT_T, T.hero_t = TACO_TIME, T.hero_f = FART_EVERY, T.first = 1;
    snprintf(c->msg, sizeof c->msg, "[TACO][FIRE] YUM! VERY SPICY!");
    c->msg_t = 2.5f;
    say(p, g_thanks, p->me, -1, 1);
    T.hi = HI_EVERY;
    if (TESTENV("BRW_LOGTACO")) LOG("taco: Redbeard eats one");
    return 1;
}

/* the flame out of the bottom of whoever stands at a, for as long as it lasts */
static void flame(Play *p, int who, int hits) {
    const Actor *a = who < 0 ? &p->pl->hero : &p->peds->p[who].a;
    Vec3 b = v3(-cosf(a->yaw), 0, sinf(a->yaw)), from = v3_add(a->pos, v3(b.x * 0.75f, 1.75f, b.z * 0.75f)), to = v3_add(from, v3(b.x * TACO_FLAME, 0.3f, b.z * TACO_FLAME));
    if (who < 0 && p->pl->in_car) { /* out behind his car */
        const Car *c = &p->pl->car;
        f32 k = MAX(1.0f, c->scale);
        b = v3(-cosf(c->yaw), 0, sinf(c->yaw)), from = v3_add(c->pos, v3(b.x * 5.2f * k, 1.6f * k, b.z * 5.2f * k)), to = v3_add(from, v3(b.x * TACO_FLAME * 1.3f, 0.3f, b.z * TACO_FLAME * 1.3f));
    }
    f32 hit = world_raycast(p->w, from, to);
    if (hit < 1.0f) to = v3_add(from, v3_scale(v3_sub(to, from), MAX(0.15f, hit)));
    combat_thin_flame(p->cmb, from, to);
    if (!hits) return;
    peds_spit_fire(p->peds, from, to, who);
    if (who >= 0 && !p->pl->in_car) { /* (Redbeard behind someone: singed) */
        Vec3 d = v3_sub(to, from), q = v3_sub(v3_add(p->me, v3(0, 1.8f, 0)), from);
        f32 l2 = d.x * d.x + d.z * d.z, t = (q.x * d.x + q.z * d.z) / MAX(l2, 0.01f), ox = q.x - d.x * t, oz = q.z - d.z * t;
        if (t > 0 && t < 1.05f && ox * ox + oz * oz < 1.4f * 1.4f && fabsf(q.y) < 3.0f) combat_damage(p->cmb, 5.0f);
    }
}
static void fart(Play *p, int who, Vec3 at) {
    f32 d = sqrtf(v3_dist2_xz(at, p->me)), v = CLAMP(1.0f - d / 70.0f, 0.0f, 1.0f), pan = who < 0 ? 0 : play_pan_of(p, at);
    if (v > 0 && g_fart) snd_play(g_fart, 2.6f * v, play_rnd(0.94f, 1.08f), pan, 0);
    if (v > 0 && p->sfx->burn) snd_play(p->sfx->burn, 0.45f * v, 1.4f, pan, 0);
    for (int k = 0; k < 6; k++)
        if (T.fl[k].t <= 0) { T.fl[k].who = who, T.fl[k].t = 0.7f; break; }
    if (TESTENV("BRW_LOGTACO")) LOG("taco: a flame from %d at %.1f %.1f", who, at.x, at.z);
}

int stand_queue(Play *p, StandQ *Q, Vec3 at, Vec3 f, f32 dt) {
    const World *w = p->w;
    Peds *ps = p->peds;
    int served = -1;
    for (int j = 0; j < Q->n; j++) { /* gone, killed, scared off, or never got there */
        const Ped *pd = &ps->p[Q->q[j]];
        Q->qt[j] += dt;
        if (pd->active && pd->tq && pd->state == PED_WALK && pd->hp > 0 && pd->sick_t <= 0 && Q->qt[j] < 45.0f) continue;
        if (pd->active) ps->p[Q->q[j]].tq = 0;
        for (int k = j + 1; k < Q->n; k++) Q->q[k - 1] = Q->q[k], Q->qt[k - 1] = Q->qt[k];
        Q->n--, j--, Q->serve = 0;
    }
    int open = !peds_shop_shut(ps, w, at);
    for (int j = 0; j < Q->n; j++) {
        Ped *pd = &ps->p[Q->q[j]];
        pd->goal = v3_add(at, v3_scale(f, STEP * (f32)j));
        pd->goal_yaw = j ? atan2f(f.z, -f.x) : atan2f(f.x, f.z); /* (the first to the counter, the others to the one before) */
        if (!open) pd->tq = 0;
    }
    if (Q->n && open && v3_dist2_xz(ps->p[Q->q[0]].a.pos, at) < 1.2f * 1.2f) {
        if ((Q->serve += dt) >= SERVE_T) {
            served = Q->q[0];
            Q->serve = 0;
            ps->p[served].tq = 0;
            ps->p[served].wait = 0.6f;
        }
    }
    if (!open || Q->n >= NQUEUE || v3_dist2_xz(p->me, at) > 140.0f * 140.0f || (Q->pick -= dt) > 0) return served;
    Q->pick = play_rnd(1.2f, 3.0f);
    int best = -1, seen = 0;
    for (int i = 0; i < MAX_STREET; i++) {
        const Ped *q = &ps->p[i];
        if (i == served || !peds_calm_walker(ps, i) || q->tq || q->taco_t > 0 || q->sick_t > 0 || q->buy || q->big || v3_dist2_xz(q->a.pos, at) > SEE * SEE || fabsf(q->a.pos.y - at.y) > 6.0f) continue;
        if (play_rnd(0, (f32)++seen) < 1.0f) best = i;
    }
    if (best < 0) return served;
    Q->q[Q->n] = best, Q->qt[Q->n++] = 0;
    ps->p[best].tq = 1, ps->p[best].talk = 0, ps->p[best].goal = ps->p[best].a.pos;
    if (TESTENV("BRW_LOGTACO") || TESTENV("BRW_LOGFISH")) LOG("%s: ped %d comes to the queue (%d)", Q->name, best, Q->n);
    return served;
}

void taco_update(Play *p, f32 dt) {
    const World *w = p->w;
    Peds *ps = p->peds;
    if (!w->taco_on) return;
    if (TESTENV("BRW_TEST_TACO")) { /* test: Redbeard has eaten one, the first flame after this many seconds */
        if (p->frame == 30) T.hero_t = TACO_TIME, T.hero_f = (f32)atof(TESTENV("BRW_TEST_TACO")), T.first = 1;
    }
    T.hi -= dt;
    if (T.hi <= 0 && !p->pl->in_car && v3_dist2_xz(w->taco_p, p->me) < 14.0f * 14.0f && speech_free(p->sfx) && !peds_shop_shut(ps, w, w->taco_p)) {
        const Sound *s = g_hi ? vb_pick(g_hi, (u32)(p->now * 977.0)) : NULL;
        if (s) speech_say(p->sfx, s, 1.8f, 1.0f, 0, -1, 1);
        T.hi = s ? HI_EVERY : 0.5f;
        vb_urgent(g_thanks);
    }
    int got = stand_queue(p, &T.q, w->taco_p, w->taco_q, dt);
    if (got >= 0) {
        ps->p[got].taco_t = TACO_TIME, ps->p[got].fart_t = FART_EVERY;
        if (TESTENV("BRW_LOGTACO")) LOG("taco: ped %d got one (%d in the queue)", got, T.q.n - 1);
    }
    for (int i = 0; i < MAX_PEDS; i++) { /* those with one inside them */
        Ped *pd = &ps->p[i];
        if (!pd->active || pd->taco_t <= 0) continue;
        pd->a.hot = (pd->taco_t -= dt) > 0;
        if (pd->state != PED_WALK || pd->hp <= 0 || pd->frozen_t > 0 || pd->slimed_t > 0 || pd->a.sit) continue;
        if (pd->taco_t > TACO_TIME - EAT_T) pd->a.aim = 0.9f;
        else if (pd->taco_t > TACO_TIME - EAT_T - 0.2f) pd->a.aim = 0;
        if ((pd->fart_t -= dt) > 0) continue;
        pd->fart_t = FART_EVERY;
        if (v3_dist2_xz(pd->a.pos, p->me) > 130.0f * 130.0f) continue;
        fart(p, i, pd->a.pos);
        if (speech_free(p->sfx) && play_rnd(0, 1) < 0.4f) say(p, g_hot, pd->a.pos, i, 0);
    }
    if (p->cmb->dead_t > 0) T.hero_t = T.hero_eat = 0;
    if (T.hero_eat > 0) {
        f32 t0 = T.hero_eat;
        T.hero_eat -= dt;
        for (int b = 1; b <= 3; b++) if (t0 > EAT_T - b * 0.8f && T.hero_eat <= EAT_T - b * 0.8f && p->sfx->punch) snd_play(p->sfx->punch, 0.45f, 1.9f + 0.1f * b, 0, 0); /* (crunch) */
    }
    if (T.hero_t > 0) {
        T.hero_t -= dt;
        if ((T.hero_f -= dt) <= 0 && !p->cmb->in_menu && p->have_hero) {
            T.hero_f = FART_EVERY;
            fart(p, -1, p->me);
            p->cmb->shake = MAX(p->cmb->shake, 0.25f);
            if (T.first) T.first = 0, say(p, g_hot, p->me, -1, 0);
        }
    }
    for (int k = 0; k < 6; k++) {
        if (T.fl[k].t <= 0) continue;
        f32 t0 = T.fl[k].t;
        T.fl[k].t -= dt;
        int who = T.fl[k].who;
        if (who >= 0 && (!ps->p[who].active || ps->p[who].state != PED_WALK)) { T.fl[k].t = 0; continue; }
        if (who < 0 && p->pl->swimming) continue; /* (only the sound) */
        if (t0 >= 0.7f || (t0 > 0.35f && T.fl[k].t <= 0.35f)) flame(p, who, 1); /* (it bites twice: at first, and half-way) */
    }
}

void taco_pose(Actor *hero) {
    hero->hot = T.hero_t > 0;
    if (T.hero_eat > 0) hero->aim = 1.0f;
}

static void in_hand(const Actor *a, f32 left) {
    f32 s = 1.1f * (0.4f + 0.6f * CLAMP(left, 0.0f, 1.0f));
    Vec3 h = actor_hand(a);
    f32 cy = cosf(a->yaw), sy = sinf(a->yaw);
    Mat4 m = {{cy * s, 0, -sy * s, 0, 0, s, 0, 0, sy * s, 0, cy * s, 0, h.x, h.y + 0.2f, h.z, 1}};
    r_draw_model(g_taco, &m);
}
void taco_draw(const Play *p) {
    if (!g_taco || !p->w->taco_on) return;
    if (T.hero_eat > 0 && p->have_hero && !p->pl->in_car) in_hand(&p->pl->hero, T.hero_eat / EAT_T);
    for (int i = 0; i < MAX_STREET; i++) {
        const Ped *pd = &p->peds->p[i];
        if (pd->active && pd->taco_t > TACO_TIME - EAT_T && pd->state == PED_WALK && v3_dist2_xz(pd->a.pos, p->eye) < 60.0f * 60.0f) in_hand(&pd->a, (pd->taco_t - TACO_TIME + EAT_T) / EAT_T);
    }
}
