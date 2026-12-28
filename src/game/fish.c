/* The ROTTEN FISH stand and what comes of it - see fish.h */
#include "fish.h"
#include "combat.h"
#include "speech.h"
#include "taco.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../platform/platform.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__3DS__) && !defined(BRW_N3DS)
#define NPUD 10
#define NSICK 5         /* people sick at a time */
#else
#define NPUD 24
#define NSICK 12
#endif
#define EAT_T 1.4f      /* from the first bite till it comes up */
#define SPEW_T 0.9f
#define PUD_T 25.0f     /* on the ground */
#define PUD_R 5.0f      /* this near one, and he sees and smells it */
#define IMMUNE_T 90.0f  /* then nothing for a while, whatever he walks past */
#define HI_EVERY 30.0f

static Model *g_fish, *g_stream, *g_pud;
static Sound *g_spew;
static VoiceSet *g_hi, *g_yuck;
static struct {
    StandQ q;
    struct { Vec3 p; f32 t, r, yaw; } pud[NPUD];
    f32 out[MAX_PEDS + 1]; /* it is coming out of him just now (the last: Redbeard) */
    f32 eat[MAX_PEDS + 1];
    f32 hero_t, hero_next, hi;
    int said;
} F;
#define HERO MAX_PEDS

static void models(Arena *a) {
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 1.2f)) return;
    mb_box(&mb, v3(-0.7f, -0.28f, -0.14f), v3(0.5f, 0.28f, 0.14f), 0xC91A09);
    mb_box(&mb, v3(-1.0f, -0.18f, -0.11f), v3(-0.7f, 0.2f, 0.11f), 0xC91A09);
    mb_box(&mb, v3(0.5f, -0.1f, -0.05f), v3(0.7f, 0.1f, 0.05f), 0xF4F0DC);
    mb_box(&mb, v3(0.7f, -0.36f, -0.06f), v3(1.0f, 0.36f, 0.06f), 0xC91A09);
    mb_box(&mb, v3(-0.88f, 0.0f, -0.17f), v3(-0.64f, 0.2f, 0.17f), 0xF4F4F0);
    g_fish = mb_finish(&mb, "rotten fish");
    if (!mb_begin(&mb, a, 4.0f)) return;
    for (int k = 0; k < 13; k++) { /* out of his mouth (0, 0, 0) in an arc along +x, 3.4 down */
        f32 t = k / 12.0f, x = 0.2f + 1.9f * t, y = -3.4f * t * t, r = 0.13f + 0.13f * t, s = (k * 5 % 3 - 1) * 0.12f * t;
        static const u32 c[3] = {0x8AA82E, 0xB4BC48, 0x6E8A24};
        mb_box(&mb, v3(x - r, y - r * 1.5f, s - r), v3(x + r, y + r * 1.2f, s + r), k % 5 == 3 ? 0xD07A28 : c[k % 3]);
    }
    g_stream = mb_finish(&mb, "spew");
    if (!mb_begin(&mb, a, 1.3f)) return;
    for (int k = 0; k < 12; k++) { /* a flat splash, lumps in it */
        f32 a0 = 6.2831853f * k / 12, a1 = 6.2831853f * (k + 1) / 12;
        f32 r0 = 0.8f + 0.2f * sinf(k * 2.6f), r1 = 0.8f + 0.2f * sinf(((k + 1) % 12) * 2.6f);
        mb_quad(&mb, v3(0, 0.02f, 0), v3(cosf(a1) * r1, 0, sinf(a1) * r1), v3(cosf(a0) * r0, 0, sinf(a0) * r0), v3(0, 0.02f, 0), k & 1 ? 0x8AA82E : 0x96B038, 1.0f);
    }
    for (int k = 0; k < 6; k++) {
        f32 an = k * 2.4f, r = 0.2f + 0.09f * k, x = cosf(an) * r, z = sinf(an) * r;
        mb_box(&mb, v3(x - 0.07f, 0, z - 0.07f), v3(x + 0.07f, 0.09f, z + 0.07f), k % 3 == 0 ? 0xD07A28 : k % 3 == 1 ? 0xC8C860 : 0xB02A18);
    }
    g_pud = mb_finish(&mb, "puddle");
}

void fish_init(Arena *a, const char *root) {
    memset(&F, 0, sizeof F);
    F.q.name = "fish";
    g_spew = snd_load(a, root, "sfx/spew.bra");
    g_hi = vb_set("voices_tts/fis_%d.bra", 1);
    g_yuck = vb_set("voices_tts/fisb_%d.bra", 1);
    if (!g_pud) models(a);
}

int fish_near(const World *w, Vec3 p) { return w->fish_on && v3_dist2_xz(w->fish_p, p) < 4.0f * 4.0f && fabsf(w->fish_p.y - p.y) < 4.0f; }

static void say(Play *p, VoiceSet *v, Vec3 at, int ped, int cut) {
    const Sound *s = v ? vb_pick(v, (u32)(p->now * 977.0) + (u32)p->frame) : NULL;
    f32 d = sqrtf(v3_dist2_xz(at, p->me));
    if (s && d < 45.0f) speech_say(p->sfx, s, 1.9f * (1.0f - d / 50.0f), 1.0f, ped >= 0 ? play_pan_of(p, at) : 0, ped, cut);
}

int fish_buy(Play *p) {
    Combat *c = p->cmb;
    if (F.eat[HERO] > 0) return 0;
    F.eat[HERO] = EAT_T, F.hero_t = SICK_TIME + EAT_T, F.hero_next = EAT_T, F.said = 0;
    F.hi = HI_EVERY;
    c->msg_t = 0;
    if (TESTENV("BRW_LOGFISH")) LOG("fish: Redbeard eats one");
    return 1;
}

/* the splash in front of a: a new one, or the one there already grows */
static void puddle(Play *p, const Actor *a) {
    Vec3 at = v3_add(a->pos, v3(cosf(a->yaw) * 2.3f, 0, -sinf(a->yaw) * 2.3f));
    f32 y = play_ground_y(p->w, at);
    if (fabsf(y - a->pos.y) > 4.0f) return; /* (over an edge, into the sea) */
    at.y = y + 0.07f;
    int k = 0;
    for (int i = 0; i < NPUD; i++) {
        if (F.pud[i].t > 0 && v3_dist2_xz(F.pud[i].p, at) < 2.2f * 2.2f && fabsf(F.pud[i].p.y - at.y) < 1.5f) { F.pud[i].t = PUD_T, F.pud[i].r = MIN(F.pud[i].r + 0.3f, 3.8f); return; }
        if (F.pud[i].t < F.pud[k].t) k = i;
    }
    F.pud[k].p = at, F.pud[k].t = PUD_T, F.pud[k].r = 2.6f, F.pud[k].yaw = play_rnd(0, 6.28f);
}

static void spew(Play *p, int who, const Actor *a) {
    f32 d = sqrtf(v3_dist2_xz(a->pos, p->me)), v = CLAMP(1.0f - d / 55.0f, 0.0f, 1.0f);
    F.out[who] = SPEW_T;
    if (v > 0 && g_spew) snd_play(g_spew, 1.6f * v, play_rnd(0.88f, 1.14f), who == HERO ? 0 : play_pan_of(p, a->pos), 0);
    if (TESTENV("BRW_LOGFISH")) LOG("fish: %d is sick at %.1f %.1f", who == HERO ? -1 : who, a->pos.x, a->pos.z);
}

int fish_sicken(Peds *ps, int i, f32 secs) {
    Ped *pd = &ps->p[i];
    int sick = 0;
    if (pd->sick_t > 0 || pd->imm_t > 0 || pd->tq || !peds_ordinary(ps, i)) return 0;
    for (int k = 0; k < MAX_PEDS; k++) sick += ps->p[k].active && ps->p[k].sick_t > 0;
    if (sick >= NSICK) return 0;
    pd->sick_t = secs, pd->spew_t = play_rnd(0.3f, 1.5f);
    return 1;
}

void fish_update(Play *p, f32 dt) {
    const World *w = p->w;
    Peds *ps = p->peds;
    if (!w->fish_on) return;
    if (TESTENV("BRW_TEST_FISH") && p->frame == 30) fish_buy(p); /* test: Redbeard has bought one */
    F.hi -= dt;
    if (F.hi <= 0 && !p->pl->in_car && v3_dist2_xz(w->fish_p, p->me) < 14.0f * 14.0f && speech_free(p->sfx) && !peds_shop_shut(ps, w, w->fish_p)) {
        const Sound *s = g_hi ? vb_pick(g_hi, (u32)(p->now * 977.0)) : NULL;
        if (s) speech_say(p->sfx, s, 1.8f, 1.0f, 0, -1, 1);
        F.hi = s ? HI_EVERY : 0.5f;
    }
    int got = stand_queue(p, &F.q, w->fish_p, w->fish_q, dt);
    if (got >= 0) {
        ps->p[got].sick_t = SICK_TIME + EAT_T, ps->p[got].spew_t = EAT_T + play_rnd(0, 0.5f), F.eat[got] = EAT_T;
        if (TESTENV("BRW_LOGFISH")) LOG("fish: ped %d got one (%d in the queue)", got, F.q.n - 1);
    }
    for (int i = 0; i < NPUD; i++) if (F.pud[i].t > 0) F.pud[i].t -= dt;
    if (TESTENV("BRW_TEST_FISH") && atoi(TESTENV("BRW_TEST_FISH")) == 2 && p->frame == 90) { /* test: some lies in front of the first walker */
        for (int i = 0; i < MAX_STREET; i++) if (peds_calm_walker(ps, i)) { puddle(p, &ps->p[i].a); break; }
    }
    int sick = 0;
    for (int i = 0; i < MAX_PEDS; i++) sick += ps->p[i].active && ps->p[i].sick_t > 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &ps->p[i];
        f32 was = F.out[i];
        F.out[i] = MAX(0.0f, was - dt);
        if (!pd->active || pd->zombie || pd->state == PED_DEAD || pd->hp <= 0) { F.out[i] = F.eat[i] = 0, pd->sick_t = 0; continue; }
        if (pd->imm_t > 0) pd->imm_t -= dt;
        if (pd->sick_t <= 0) { /* past a puddle: his stomach turns */
            F.eat[i] = 0;
            if (pd->imm_t > 0 || sick >= NSICK || !peds_calm_walker(ps, i) || pd->tq) continue;
            for (int k = 0; k < NPUD; k++)
                if (F.pud[k].t > 0 && v3_dist2_xz(F.pud[k].p, pd->a.pos) < PUD_R * PUD_R && fabsf(F.pud[k].p.y - pd->a.pos.y) < 2.5f) {
                    pd->sick_t = SICK_TIME, pd->spew_t = play_rnd(0.4f, 1.2f), sick++;
                    if (TESTENV("BRW_LOGFISH")) LOG("fish: ped %d walks past it and feels sick (%d of them)", i, sick);
                    break;
                }
            continue;
        }
        if ((pd->sick_t -= dt) <= 0) pd->imm_t = IMMUNE_T;
        if (F.eat[i] > 0) { F.eat[i] -= dt, pd->a.aim = F.eat[i] > 0 ? 0.9f : 0.0f; }
        if (was > 0) pd->wait = MAX(pd->wait, 0.2f); /* (he stands still for it) */
        if (was > SPEW_T * 0.5f && F.out[i] <= SPEW_T * 0.5f) puddle(p, &pd->a);
        if (pd->state != PED_WALK || pd->frozen_t > 0 || pd->slimed_t > 0 || pd->a.sit || pd->riding || pd->held) continue;
        if ((pd->spew_t -= dt) > 0) continue;
        pd->spew_t = SICK_EVERY + SPEW_T;
        if (v3_dist2_xz(pd->a.pos, p->me) > 130.0f * 130.0f) continue;
        spew(p, i, &pd->a);
        if (speech_free(p->sfx) && play_rnd(0, 1) < 0.08f) say(p, g_yuck, pd->a.pos, i, 0);
    }
    /* Redbeard */
    f32 was = F.out[HERO];
    F.out[HERO] = MAX(0.0f, was - dt);
    if (p->cmb->dead_t > 0) F.hero_t = F.eat[HERO] = F.out[HERO] = 0;
    if (was > SPEW_T * 0.5f && F.out[HERO] <= SPEW_T * 0.5f && !p->pl->in_car && !p->pl->swimming) puddle(p, &p->pl->hero);
    if (F.eat[HERO] > 0) {
        f32 t0 = F.eat[HERO];
        F.eat[HERO] -= dt;
        for (int b = 1; b <= 2; b++) if (t0 > EAT_T - b * 0.5f && F.eat[HERO] <= EAT_T - b * 0.5f && p->sfx->punch) snd_play(p->sfx->punch, 0.4f, 1.5f + 0.1f * b, 0, 0); /* (munch) */
    }
    if (F.hero_t > 0) {
        F.hero_t -= dt;
        if ((F.hero_next -= dt) <= 0 && !p->cmb->in_menu && p->have_hero) {
            F.hero_next = SICK_EVERY + SPEW_T;
            spew(p, HERO, &p->pl->hero);
            if (!F.said) {
                Combat *c = p->cmb;
                F.said = 1;
                snprintf(c->msg, sizeof c->msg, "[FISH][WARN] YUCK! IT WAS ROTTEN!");
                c->msg_t = 2.5f;
            } else if (F.said == 1) F.said = 2, say(p, g_yuck, p->me, -1, 0);
        }
    }
}

void fish_pose(Actor *hero) { if (F.eat[HERO] > 0) hero->aim = 1.0f; }

static void one(const Actor *a, int i, f32 now) {
    f32 cy = cosf(a->yaw), sy = sinf(a->yaw);
    if (F.eat[i] > 0) { /* in his hand */
        f32 s = 0.75f * (0.35f + 0.65f * F.eat[i] / EAT_T);
        Vec3 h = actor_hand(a);
        Mat4 m = {{sy * s, 0, cy * s, 0, 0, s, 0, 0, -cy * s, 0, sy * s, 0, h.x, h.y + 0.2f, h.z, 1}};
        if (g_fish) r_draw_model(g_fish, &m);
    }
    if (F.out[i] > 0 && g_stream) { /* it shakes on its way down, and dries up at the end */
        f32 k = CLAMP(F.out[i] / 0.25f, 0.0f, 1.0f), t = SPEW_T - F.out[i], g = CLAMP(t / 0.18f, 0.15f, 1.0f), j = 1.0f + 0.12f * sinf(now * 47.0f + i);
        f32 sx = g * j, h = 1.24f * g * (0.9f + 0.1f * j), z = MAX(0.15f, k) * (1.0f + 0.25f * sinf(now * 61.0f + i));
        Mat4 m = {{cy * sx, 0, -sy * sx, 0, 0, h, 0, 0, sy * z, 0, cy * z, 0, a->pos.x + cy * 0.75f, a->pos.y + 4.3f, a->pos.z - sy * 0.75f, 1}};
        r_draw_model(g_stream, &m);
    }
}
void fish_draw(const Play *p) {
    for (int i = 0; i < NPUD && g_pud; i++) {
        if (F.pud[i].t <= 0 || v3_dist2_xz(F.pud[i].p, p->eye) > 110.0f * 110.0f) continue;
        f32 r = F.pud[i].r * MIN(1.0f, 0.3f + (PUD_T - F.pud[i].t) * 3.0f) * CLAMP(F.pud[i].t / 3.0f, 0.0f, 1.0f), c = cosf(F.pud[i].yaw) * r, s = sinf(F.pud[i].yaw) * r;
        Vec3 q = F.pud[i].p;
        Mat4 m = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, q.x, q.y, q.z, 1}};
        r_draw_model(g_pud, &m);
    }
    for (int i = 0; i < MAX_PEDS; i++)
        if (p->peds->p[i].active && (F.out[i] > 0 || F.eat[i] > 0) && v3_dist2_xz(p->peds->p[i].a.pos, p->eye) < 90.0f * 90.0f) one(&p->peds->p[i].a, i, (f32)p->now);
    if (p->have_hero && !p->pl->in_car) one(&p->pl->hero, HERO, (f32)p->now);
}
