/* The people on the street go shopping - see shopping.h */
#include "shopping.h"
#include "burger.h"
#include "carvis.h"
#include "toilet.h"
#include "tornado.h"
#include "../audio/audio.h"
#include "../platform/platform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__3DS__) && !defined(BRW_N3DS)
#define NSHOPPER 2 /* on their way in or out at once */
#define NBOUGHT 5  /* walking about with something they bought */
#else
#define NSHOPPER 4
#define NBOUGHT 12
#endif
#define SEE 65.0f
#define NEAR 150.0f     /* Redbeard this close to the shop */
#define CHOOSE_T 2.4f   /* at the goods */
#define TRIP_T 60.0f    /* gives up */
#define EAT_T 3.0f
#define SHOW_T 2.5f     /* growing / shrinking */

enum { S_FRONT, S_DOOR, S_IN, S_OUT, S_LEFT }; /* on his way to: the shop, in at the door, the goods, the door again, the street */
static struct {
    struct { int who, shop, step, spot, ch; f32 t, wait; } s[NSHOPPER]; /* spot: WC_*, ch: its sound */
    int n;
    f32 pick;
    f32 bump[MAX_PEDS];
    struct { f32 t; int ice; } eat[MAX_PEDS];
    f32 whirl[MAX_PEDS]; /* 0..1: his tornado */
    f32 temper[MAX_STREET]; /* with a gun: until he goes for somebody */
    f32 went[MAX_STREET];  /* been to the toilet: not again for so long */
} S;

void shopping_init(void) { memset(&S, 0, sizeof S); }

static const char *k_what[BUY_COUNT] = {"nothing", "jump", "speed", "double health", "giant", "food", "muscles", "clothes", "tornado"};

static void effect_off(Peds *ps, int i) {
    Ped *pd = &ps->p[i];
    Actor *a = &pd->a;
    if (pd->buy == BUY_GIANT) peds_set_giant(ps, i, 0);
    if (pd->buy == BUY_METAL) a->paint = 0;
    a->fat_body = a->fat_legs = a->fat_head = a->arm_k = a->leg_k = 0, a->speed_mul = a->jump_mul = 0;
    pd->pace = pd->buy_pace, pd->buy = BUY_NONE, pd->buy_t = pd->buy_k = 0;
}
static void effect_on(Peds *ps, int i, int what) {
    Ped *pd = &ps->p[i];
    pd->buy = (u8)what, pd->buy_t = BUY_TIME, pd->buy_k = 0, pd->buy_pace = pd->pace;
    switch (what) {
    case BUY_JUMP: pd->a.jump_mul = 1.5f; break;
    case BUY_SPEED: pd->pace = 1.0f; break;
    case BUY_METAL: pd->a.paint = 0xC4CCD4, pd->hp *= 3; break;
    case BUY_GIANT: peds_set_giant(ps, i, 1); break;
    case BUY_FAT: pd->a.speed_mul = 0.7f, S.eat[i].t = EAT_T; break;
    case BUY_CLOTHES: peds_dress(ps, i, play_rnd(0, 1) < 0.25f ? 1 + (int)play_rnd(0, CAR_PAINTS - 1.01f) : 0); break;
    case BUY_TORNADO: S.whirl[i] = 0; break;
    }
}

static void buys(Play *p, int i, int kind) {
    static const u8 guns[] = {1, 2, 9, 6, 4, 5, 7, 10, 11, 8}; /* (Ped.armed: all ten the shop has) */
    static const u8 power[] = {BUY_JUMP, BUY_JUMP, BUY_SPEED, BUY_METAL, BUY_GIANT};
    Ped *pd = &p->peds->p[i];
    const char *t = TESTENV("BRW_TEST_POWER"); /* test: this one of them */
    if (kind == CUST_GUN) {
        pd->armed = guns[(int)play_rnd(0, sizeof guns - 0.01f)], pd->hothead = 1;
        pd->shoot_t = play_rnd(0.5f, 1.5f), pd->sign = 0, S.temper[i] = play_rnd(3.0f, 7.0f);
    } else if (kind == CUST_POWER) effect_on(p->peds, i, t ? atoi(t) : power[(int)play_rnd(0, sizeof power - 0.01f)]);
    else if (kind == CUST_GYM) effect_on(p->peds, i, BUY_STRONG);
    else if (kind == CUST_CLOTHES) effect_on(p->peds, i, BUY_CLOTHES);
    else if (kind == CUST_WIND) effect_on(p->peds, i, BUY_TORNADO);
    else effect_on(p->peds, i, BUY_FAT), S.eat[i].ice = kind == CUST_ICE;
    f32 v = 1.0f - sqrtf(v3_dist2_xz(pd->a.pos, p->me)) / 50.0f;
    if (v > 0 && p->sfx->coin) snd_play(p->sfx->coin, 0.6f * v, 1.0f, play_pan_of(p, pd->a.pos), 0);
    if (TESTENV("BRW_LOGSHOP")) LOG("shopping: ped %d bought %s (gun %d) in shop kind %d", i, k_what[pd->buy], pd->armed, kind);
}

static int shopper(const Peds *ps, int i, int kind) { return peds_calm_walker(ps, i) || (kind == CUST_GUN && peds_marcher(ps, i)); } /* (the activists: guns) */

/* the ones with a gun use it: every now and then one goes for somebody near him - a zombie first, an activist for an officer; the rest
 * for whoever it is. It ends when one of them is down, or out of reach (peds.c: foe) */
#if defined(__3DS__) && !defined(BRW_N3DS)
#define NTEMPER 2 /* at it at once */
#else
#define NTEMPER 4
#endif
#define TEMPER_R 34.0f
static void tempers(Play *p, f32 dt) {
    Peds *ps = p->peds;
    int busy = 0;
    for (int i = 0; i < MAX_STREET; i++) busy += ps->p[i].active && ps->p[i].hothead && ps->p[i].foe;
    for (int i = 0; i < MAX_STREET; i++) {
        Ped *pd = &ps->p[i];
        if (!pd->active || !pd->hothead || !pd->armed || pd->tq || pd->foe) continue;
        if ((S.temper[i] -= dt) > 0) continue;
        S.temper[i] = 1.5f;
        if (busy >= NTEMPER || !(peds_calm_walker(ps, i) || pd->demo) || pd->state != PED_WALK || pd->hostile || pd->flee_t > 0 || v3_dist2_xz(pd->a.pos, p->me) > 130.0f * 130.0f) continue;
        int best = -1;
        f32 bd = TEMPER_R * TEMPER_R;
        for (int k = 0; k < MAX_PEDS; k++) {
            const Ped *o = &ps->p[k];
            int z = o->active && o->zombie && o->hp > 0 && o->state == PED_WALK, law = pd->demo && o->active && (o->pcop || o->cop == 1) && o->state == PED_WALK && o->hp > 0;
            if (k == i || (!z && !law && !((peds_calm_walker(ps, k) || (!pd->demo && peds_marcher(ps, k))) && !o->tq)) || fabsf(o->a.pos.y - pd->a.pos.y) > 6.0f) continue;
            f32 d = v3_dist2_xz(o->a.pos, pd->a.pos) * (z || law ? 0.3f : 1.0f);
            if (d < bd && world_raycast(p->w, v3_add(pd->a.pos, v3(0, 3.0f, 0)), v3_add(o->a.pos, v3(0, 3.0f, 0))) > 0.97f) bd = d, best = k;
        }
        if (best < 0) continue;
        S.temper[i] = play_rnd(8.0f, 18.0f), busy++;
        pd->foe = best + 1, pd->talk = 0, pd->wait = 0, pd->shoot_t = play_rnd(0.3f, 0.9f);
        if (TESTENV("BRW_LOGSHOP")) LOG("shopping: ped %d (%s, gun %d) goes for ped %d%s", i, pd->demo ? "activist" : "walker", pd->armed, best, ps->p[best].zombie ? " (zombie)" : "");
    }
}

static void wc_off(Peds *ps, int j) { /* up from the toilet, the water off */
    Actor *a = &ps->p[S.s[j].who].a;
    if (S.s[j].ch >= 0) snd_stop(S.s[j].ch);
    S.s[j].ch = -1;
    if (S.s[j].wait <= 0 || S.s[j].spot < 0) return;
    a->sit = 0, a->leg_tint = 0, a->hold2 = 0, a->punch = 0, S.s[j].wait = 0;
}
static void drop(Peds *ps, int j) {
    wc_off(ps, j);
    if (ps->p[S.s[j].who].tq == 2) ps->p[S.s[j].who].tq = 0;
    S.s[j] = S.s[--S.n];
}

static void trips(Play *p, f32 dt) {
    const World *w = p->w;
    Peds *ps = p->peds;
    for (int j = 0; j < S.n; j++) {
        int i = S.s[j].who;
        Ped *pd = &ps->p[i];
        const __typeof__(w->custom[0]) *c = &w->custom[S.s[j].shop];
        S.s[j].t += dt;
        if (!pd->active || pd->state == PED_DEAD || pd->hp <= 0 || pd->zombie || S.s[j].t > TRIP_T) { drop(ps, j--); continue; }
        if (pd->tq != 2) { /* frightened, knocked over, in a fight: before the door he forgets it, inside he comes out afterwards */
            if (S.s[j].step <= S_FRONT) { drop(ps, j--); continue; }
            wc_off(ps, j);
            if (!shopper(ps, i, c->kind)) continue;
            pd->tq = 2;
            if (S.s[j].step < S_OUT) S.s[j].step = S_OUT;
        }
        if (S.s[j].step < S_IN && peds_shop_shut(ps, w, c->till)) {
            if (S.s[j].step == S_FRONT) { drop(ps, j--); continue; }
            S.s[j].step = S_LEFT;
        }
        const Vec3 at[] = {c->front, c->door, c->kind == CUST_WC ? toilet_npc_stand(w, c->wc, S.s[j].spot) : c->in, c->door, c->front};
        Vec3 g = at[S.s[j].step];
        pd->goal = g;
        pd->goal_yaw = atan2f(-(c->till.z - g.z), c->till.x - g.x);
        if (S.s[j].spot >= 0 && S.s[j].wait > 0) continue; /* (busy: shopping_late) */
        if (S.s[j].spot >= 0 && S.s[j].step == S_IN && toilet_used(c->wc) == S.s[j].spot) S.s[j].step = S_OUT; /* (Redbeard was first) */
        if (v3_dist2_xz(pd->a.pos, g) > 1.3f * 1.3f || fabsf(pd->a.pos.y - g.y) > 5.0f) continue;
        if (S.s[j].step == S_IN && S.s[j].spot >= 0) { S.s[j].wait = 1e-3f; if (TESTENV("BRW_LOGSHOP")) LOG("shopping: f%d ped %d on toilet %d: %s (%.0f %.0f)", p->frame, i, c->wc, S.s[j].spot == WC_SINK ? "sink" : S.s[j].spot == WC_TOILET ? "toilet" : "urinal", w->wc[c->wc].at[S.s[j].spot].x, w->wc[c->wc].at[S.s[j].spot].z); continue; }
        if (S.s[j].step == S_IN) {
            if ((S.s[j].wait += dt) < CHOOSE_T) { pd->a.cheer = c->kind == CUST_GYM ? 0.5f + 0.5f * sinf((f32)p->now * 6.0f) : 0.0f; continue; } /* (lifting) */
            pd->a.cheer = 0;
            if (!peds_shop_shut(ps, w, c->till)) buys(p, i, c->kind);
        }
        if (S.s[j].step++ == S_LEFT) S.s[j].step = S_LEFT, drop(ps, j--);
    }
    if (S.n >= NSHOPPER || !w->ncustom || (S.pick -= dt) > 0) return;
    S.pick = play_rnd(1.5f, 4.0f);
    const char *only = TESTENV("BRW_SHOP_KIND"); /* test: only this kind of shop */
    int nb = 0, shop = -1, seen = 0, best = -1;
    for (int i = 0; i < MAX_STREET; i++) nb += ps->p[i].active && (ps->p[i].buy || ps->p[i].hothead);
    if (nb + S.n >= NBOUGHT) return;
    for (int k = 0; k < w->ncustom; k++) { /* a shop near Redbeard, nobody on his way there yet */
        int busy = 0;
        for (int j = 0; j < S.n; j++) busy |= S.s[j].shop == k;
        Vec3 f = w->custom[k].front;
        if (only && w->custom[k].kind != atoi(only)) continue;
        if (busy || v3_dist2_xz(f, p->me) > NEAR * NEAR || fabsf(f.y - p->me.y) > 60.0f || peds_shop_shut(ps, w, w->custom[k].till)) continue;
        if (play_rnd(0, (f32)++seen) < 1.0f) shop = k;
    }
    if (shop < 0) return;
    Vec3 f = v3_add(w->custom[shop].front, v3(0, 2.5f, 0));
    seen = 0;
    for (int i = 0; i < MAX_STREET; i++) {
        const Ped *q = &ps->p[i];
        int march = peds_marcher(ps, i);
        if (!shopper(ps, i, w->custom[shop].kind) || q->tq || q->buy || q->hothead || q->taco_t > 0 || q->sick_t > 0 || q->big || q->mini || q->talk || (w->custom[shop].kind == CUST_WC && S.went[i] > 0) || v3_dist2_xz(q->a.pos, f) > SEE * SEE || fabsf(q->a.pos.y - f.y) > 9.0f) continue;
        if (world_raycast(w, v3_add(q->a.pos, v3(0, 2.5f, 0)), f) < 0.99f) continue; /* (nothing in his way) */
        if (play_rnd(0, (f32)++seen) < (march ? 3.0f : 1.0f)) best = i;
    }
    if (best < 0) return;
    S.s[S.n].ch = -1, S.s[S.n].spot = -1;
    if (w->custom[shop].kind == CUST_WC) S.s[S.n].spot = TESTENV("BRW_WC_SPOT") ? atoi(TESTENV("BRW_WC_SPOT")) : (int)play_rnd(0, 2.99f), S.went[best] = 180.0f;
    S.s[S.n].who = best, S.s[S.n].shop = shop, S.s[S.n].step = S_FRONT, S.s[S.n].t = S.s[S.n].wait = 0, S.n++;
    ps->p[best].tq = 2, ps->p[best].goal = ps->p[best].a.pos;
    if (TESTENV("BRW_LOGSHOP")) LOG("shopping: ped %d%s goes to shop %d (kind %d)", best, ps->p[best].demo ? " (activist)" : "", shop, w->custom[shop].kind);
}

/* he runs into people - or lands on their heads */
static void bumps(Play *p, int i) {
    Peds *ps = p->peds;
    const Ped *pd = &ps->p[i];
    const Actor *a = &pd->a;
    int jump = pd->buy == BUY_JUMP;
    f32 r = jump ? 1.9f : pd->buy == BUY_FAT ? 3.0f : pd->buy == BUY_GIANT ? 3.4f : 2.2f, push = pd->buy == BUY_FAT ? 9.0f : 21.0f; /* (20 up: off their feet) */
    if (jump ? a->on_ground || a->vel.y > -2.0f : a->speed < 2.0f) return;
    for (int k = 0; k < MAX_STREET; k++) {
        const Ped *o = &ps->p[k];
        if (k == i || S.bump[k] > 0 || !peds_calm_walker(ps, k) || o->tq) continue;
        Vec3 d = v3_sub(o->a.pos, a->pos);
        f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (l > r || (jump ? d.y > -1.0f || d.y < -5.5f : fabsf(d.y) > 3.0f)) continue;
        if (!jump && (d.x * a->vel.x + d.z * a->vel.z) < 0) continue; /* (only those in front) */
        S.bump[k] = 4.0f;
        peds_bump(ps, i, k, v3(d.x / l, 0, d.z / l), push);
        f32 v = 1.0f - sqrtf(v3_dist2_xz(o->a.pos, p->me)) / 50.0f;
        if (v > 0 && p->sfx->punch) snd_play(p->sfx->punch, 0.8f * v, 0.8f, play_pan_of(p, o->a.pos), 0);
        if (TESTENV("BRW_LOGSHOP")) LOG("shopping: ped %d (%s) bumps into ped %d", i, k_what[pd->buy], k);
    }
}

void shopping_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    trips(p, dt);
    tempers(p, dt);
    if (TESTENV("BRW_TEST_BUY") && p->frame == 90) /* test: everyone about has been in this kind of shop */
        for (int i = 0; i < MAX_STREET; i++) if (shopper(ps, i, atoi(TESTENV("BRW_TEST_BUY"))) && !ps->p[i].buy) buys(p, i, atoi(TESTENV("BRW_TEST_BUY")));
    if (TESTENV("BRW_TEST_BUY_KILL") && p->frame == 150) /* test: whoever bought a gun falls */
        for (int i = 0; i < MAX_STREET; i++) if (ps->p[i].active && ps->p[i].hothead) peds_hurt(ps, i, 99, v3(1, 0, 0), 0);
    if (TESTENV("BRW_TEST_BUY_SHOW") && p->frame >= 90 && p->frame < 90 + atoi(TESTENV("BRW_TEST_BUY_SHOW"))) { /* test: four of them held in front of the camera for so many frames */
        int n = 0;
        for (int i = 0; i < MAX_STREET && n < 4; i++) {
            if (!ps->p[i].active || !ps->p[i].buy) continue;
            f32 l = sqrtf(p->cam_fwd.x * p->cam_fwd.x + p->cam_fwd.z * p->cam_fwd.z) + 1e-4f, fx = p->cam_fwd.x / l, fz = p->cam_fwd.z / l, s = -7.5f + 5.0f * (f32)n++;
            ps->p[i].a.pos.x = p->me.x + fx * 9.0f - fz * s, ps->p[i].a.pos.z = p->me.z + fz * 9.0f + fx * s;
            if (p->frame == 90) ps->p[i].a.pos.y = p->me.y + 0.5f;
            ps->p[i].a.yaw = atan2f(fz, -fx) + 0.4f;
        }
    }
    for (int i = 0; i < MAX_STREET; i++) {
        if (S.bump[i] > 0) S.bump[i] -= dt;
        if (S.went[i] > 0) S.went[i] -= dt;
        Ped *pd = &ps->p[i];
        if (!pd->active || !pd->buy) { S.eat[i].t = S.whirl[i] = 0; continue; }
        if (pd->state == PED_DEAD || pd->hp <= 0) { S.whirl[i] = 0; continue; }
        Actor *a = &pd->a;
        if (S.eat[i].t > 0) {
            S.eat[i].t -= dt;
            if (pd->state == PED_WALK) a->aim = S.eat[i].t > 0 ? 0.9f : 0.0f;
        } else pd->buy_k = pd->buy_t > SHOW_T ? MIN(1.0f, pd->buy_k + dt / SHOW_T) : MAX(0.0f, pd->buy_k - dt / SHOW_T);
        if (pd->buy == BUY_FAT) a->fat_body = 1.0f + (BURGER_FULL_BODY - 1.0f) * pd->buy_k, a->fat_legs = 1.0f + (BURGER_FULL_LEGS - 1.0f) * pd->buy_k, a->fat_head = 1.0f + (BURGER_FULL_HEAD - 1.0f) * pd->buy_k;
        if (pd->buy == BUY_STRONG) a->arm_k = 1.0f + 1.4f * pd->buy_k, a->leg_k = 1.0f + 0.5f * pd->buy_k;
        if (pd->buy == BUY_SPEED) a->speed_mul = pd->tq ? 0.0f : 1.15f;
        if (pd->buy == BUY_TORNADO) { /* 5 s of wind, 6 s of rest */
            int on = pd->state == PED_WALK && !pd->tq && fmodf(pd->buy_t, 11.0f) > 6.0f && v3_dist2_xz(a->pos, p->me) < 130.0f * 130.0f;
            S.whirl[i] = CLAMP(S.whirl[i] + (on ? 1.8f : -1.6f) * dt, 0.0f, 1.0f);
            int n = on && S.whirl[i] > 0.5f ? tornado_npc_blow(p, i, dt) : 0;
            f32 v = 0.8f - sqrtf(v3_dist2_xz(a->pos, p->me)) / 60.0f;
            if (n && v > 0 && p->sfx->swish) snd_play(p->sfx->swish, v, 0.8f, play_pan_of(p, a->pos), 0);
            if (n && TESTENV("BRW_LOGSHOP")) LOG("shopping: ped %d's tornado throws %d", i, n);
        }
        if ((pd->buy_t -= dt) <= 0) { effect_off(ps, i); continue; }
        if (pd->state == PED_WALK && !pd->tq && pd->buy != BUY_CLOTHES && pd->buy != BUY_TORNADO && pd->buy != BUY_METAL && pd->frozen_t <= 0 && pd->slimed_t <= 0) bumps(p, i);
    }
}

void shopping_late(Play *p, f32 dt) {
    for (int j = 0; j < S.n; j++) {
        Ped *pd = &p->peds->p[S.s[j].who];
        int wc = p->w->custom[S.s[j].shop].wc;
        if (S.s[j].spot < 0 || S.s[j].wait <= 0 || S.s[j].step != S_IN) continue;
        if (!pd->active || pd->tq != 2 || pd->state != PED_WALK || pd->hp <= 0) { wc_off(p->peds, j); continue; }
        if (toilet_npc(p, &pd->a, wc, S.s[j].spot, &S.s[j].wait, &S.s[j].ch, dt)) continue;
        S.s[j].wait = 0, S.s[j].step = S_OUT;
        if (TESTENV("BRW_LOGSHOP")) LOG("shopping: ped %d done on toilet %d", S.s[j].who, wc);
    }
}

void shopping_draw_air(const Play *p) {
    for (int i = 0; i < MAX_STREET; i++)
        if (S.whirl[i] > 0 && p->peds->p[i].active && v3_dist2_xz(p->peds->p[i].a.pos, p->eye) < 160.0f * 160.0f) tornado_npc_draw(p->peds->p[i].a.pos, S.whirl[i]);
}

void shopping_draw(const Play *p) {
    for (int j = 0; j < S.n; j++) {
        const Actor *a = &p->peds->p[S.s[j].who].a;
        if (S.s[j].spot >= 0 && S.s[j].wait > 0 && v3_dist2_xz(a->pos, p->eye) < 45.0f * 45.0f) toilet_npc_draw(p->w, a, p->w->custom[S.s[j].shop].wc, S.s[j].spot, S.s[j].wait);
    }
    for (int i = 0; i < MAX_STREET; i++) {
        const Ped *pd = &p->peds->p[i];
        if (S.eat[i].t > 0 && pd->active && pd->buy == BUY_FAT && pd->state == PED_WALK && v3_dist2_xz(pd->a.pos, p->eye) < 60.0f * 60.0f) burger_in_hand(&pd->a, S.eat[i].ice, S.eat[i].t / EAT_T);
    }
}
