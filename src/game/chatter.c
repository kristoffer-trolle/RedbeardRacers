/* Situational lines (chatter.h) */
#include <stdio.h>

#include "chatter.h"
#include "speech.h"
#include "../platform/platform.h"

#define CHAT_VOL 3.9f /* as the other spoken lines (drive.c VOICE_VOL) */
#define CHAT_R 45.0f  /* heard within this distance */

enum { L_CAR, L_HELI, L_RIDE, L_FAST, L_BUMP, L_CHEER, L_BOOM, L_HIT, L_HITF, L_COUNT };
static const char *k_set[L_COUNT] = {"pcar", "pheli", "prid", "pfst", "pbmp", "pchr", "pbm", "hit", "hitf"};
static struct { VoiceSet *s; int n; u32 rot; } g_l[L_COUNT]; /* (streamed: voicebank.h) */
static f32 g_cool[L_COUNT]; /* each kind of line: not again before this has run out */

void chatter_init(Arena *a, const char *root) {
    (void)a, (void)root;
    for (int k = 0; k < L_COUNT; k++) {
        char f[48];
        snprintf(f, sizeof f, "voices_tts/%s_%%d.bra", k_set[k]);
        g_l[k].s = vb_set(f, 32);
        g_l[k].n = vb_count(g_l[k].s);
        g_cool[k] = 0;
    }
}

/* one of the set's lines (in turn: never the same twice in a row) from person ped (-1: at Redbeard / his car).
 * cut_in: a line that only fits right now stops whoever is talking. 1 = said. */
static int say(Play *p, int set, int ped, f32 vol, int cut_in, f32 cool) {
    Sfx *x = p->sfx;
    if (!g_l[set].n || g_cool[set] > 0) return 0;
    if (!cut_in && !speech_free(x)) return 0;
    Vec3 at = ped >= 0 ? p->peds->p[ped].a.pos : p->me, d = v3_sub(at, p->eye);
    f32 l = v3_len(v3_sub(at, p->me));
    if (l > CHAT_R) return 0;
    Vec3 rt = v3(-p->cam_fwd.z, 0, p->cam_fwd.x); /* the camera's right: pan */
    f32 dl = v3_len(d), pan = dl > 1.0f ? CLAMP(v3_dot(d, rt) / dl, -1.0f, 1.0f) * 0.7f : 0.0f;
    f32 pitch = 0.9f + (f32)(((ped < 0 ? 3 : ped) * 37) % 9) * 0.025f;
    const Sound *ln = vb_pick(g_l[set].s, g_l[set].rot++);
    if (!ln) return 0; /* (none in memory just now) */
    speech_say(x, ln, vol * CHAT_VOL * powf(1.0f - l / CHAT_R, 1.4f), pitch, pan, ped, cut_in);
    g_cool[set] = cool;
    if (TESTENV("BRW_LOGCHAT")) LOG("chatter: %s (ped %d, %.0f away)", k_set[set], ped, l);
    return 1;
}

/* the nearest of his pirate friends (base pirates, hired, converted) standing within r (riding: the ones on his car) */
static int nearest_friend(const Play *p, f32 r, int riding, int not_this) {
    const Peds *ps = p->peds;
    int best = -1;
    f32 bd = r * r;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *pd = &ps->p[i];
        if (i == not_this || !pd->active || pd->state != PED_WALK || pd->flee_t > 0 || pd->frozen_t > 0 || pd->skuddi) continue; /* (Skuddi has his own lines) */
        if (riding ? !pd->riding : (pd->riding || !peds_loyal(ps, i))) continue;
        Vec3 d = v3_sub(pd->a.pos, p->me);
        f32 dd = d.x * d.x + d.z * d.z;
        if (dd < bd) bd = dd, best = i;
    }
    return best;
}

void chatter_update(Play *p, f32 dt, f32 car_speed, f32 car_bump, int booms) {
    const World *w = p->w;
    const Peds *ps = p->peds;
    const PlayerState *pl = p->pl;
    for (int k = 0; k < L_COUNT; k++) g_cool[k] -= dt;

    /* coming home by car / helicopter: a pirate at the base says something about it (once per visit) */
    static int away; /* (not at the start: he begins at home) */
    static f32 home_t;
    if (w->pirate_home.y != 0) {
        Vec3 d = v3_sub(p->me, w->pirate_home);
        f32 dh = sqrtf(d.x * d.x + d.z * d.z);
        if (dh > 170.0f) away = 1, home_t = 0;
        if (away && dh < 90.0f && pl->in_car && (!pl->heli || pl->car.on_ground || pl->car.pos.y < w->pirate_home.y + 25.0f)) {
            int f = nearest_friend(p, 55.0f, 0, -1);
            if (f >= 0 && say(p, pl->heli ? L_HELI : L_CAR, f, 1.1f, 1, 0)) away = 0;
            if ((home_t += dt) > 8.0f) away = 0; /* (nobody about: let it be) */
        }
    }

    /* riding with him: talk about the trip, more about the speed when he goes fast, "pas på!" when he crashes */
    static f32 ride_t = 5.0f;
    if (pl->in_car) {
        int r = nearest_friend(p, 12.0f, 1, -1);
        if (r >= 0 && car_bump > 14.0f) say(p, L_BUMP, r, 1.0f, 1, 3.0f);
        else if (r >= 0 && (ride_t -= dt) <= 0) {
            ride_t = 7.0f + play_rnd(0.0f, 5.0f);
            say(p, fabsf(car_speed) > 35.0f && play_rnd(0, 1) < 0.6f ? L_FAST : L_RIDE, r, 0.9f, 0, 0);
        }
    }

    /* this frame's events: an enemy he beat (cheers), a bang (whoops), someone ordinary he hurt (his name) */
    int boom = booms > 0;
    for (int e = 0; e < ps->nev; e++) {
        const PedEvent *ev = &ps->ev[e];
        const Ped *v = &ps->p[ev->ped];
        if (ev->type == PEV_BOOM) boom = 1;
        if (!v->hero_dmg || peds_loyal(ps, ev->ped)) continue;
        int enemy = (v->post && w->posts[v->post - 1].role == POST_GANG) || v->squad || v->cop || v->berserk || v->bomber ||
                    v->hostile || v->brawl_t > 0 || v->foe || v->raider;
        if (ev->type == PEV_DIE && enemy) {
            int f = nearest_friend(p, 40.0f, 0, ev->ped);
            if (f < 0) f = nearest_friend(p, 12.0f, 1, -1);
            if (f >= 0) say(p, L_CHEER, f, 1.0f, 0, 3.5f);
        } else if (ev->type == PEV_HURT && !enemy && !v->demo && v->hp > 0) { /* (the demonstrators have their own lines) */
            static int she;
            say(p, (she++ & 1) ? L_HITF : L_HIT, ev->ped, 1.1f, 1, 2.0f);
        }
    }
    if (boom) {
        int f = nearest_friend(p, 60.0f, 0, -1);
        if (f < 0) f = nearest_friend(p, 12.0f, 1, -1);
        if (f >= 0) say(p, L_BOOM, f, 1.0f, 0, 4.0f);
    }
}
