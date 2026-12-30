/* Governor Broadside and the king: their cars among the traffic, their weapons, the way home, the mines, his figure on the fort (see governor.h) */
#include "governor.h"
#include "giga.h"
#include "race.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include "../asset/meshbuild.h"
#include "carvis.h"
#include "speech.h"
#include "icons.h"
#include "atmos.h"
#include "police.h"
#include "military.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { GV_WAIT, GV_GUARD, GV_ROAM, GV_FLEE, GV_HOME }; /* no car / round the fort / out / hit: on his way home / there */
#define GOV_SEE 45.0f       /* he shoots at what he sees this close */
#define GOV_SHOOT_CD 1.4f
#define SHOT_KING 0.35f     /* (the arrows: as long as combat.c flies them) */
#define SHOT_T 0.22f        /* his bullet's flight, drawn as a burning streak */
#define GOV_FLEE_CRUISE 15.0f /* (the others: 26) - home, slowly */
#define GOV_QUIET 45.0f     /* at home: not hit for this long - out again */
#define GOV_MINE_EVERY 2.2f
#define MAX_MINE 8          /* his and Redbeard's together: one more and the oldest goes */
#define OWN_CD 0.7f         /* between Redbeard's own mines */
#define MINE_ARM 0.8f
#define MINE_LIFE 40.0f     /* his */
#define OWN_LIFE 300.0f     /* Redbeard's own */
#define MINE_R 4.4f         /* someone this close: it blows */
#define MINE_BLAST 8.5f
#define OWN_R 1.6f          /* Redbeard's own go off this much further away ... */
#define OWN_BLAST 13.0f     /* ... and reach further, with a bigger bang */
#define GOV_SAY_R 90.0f
#define FIG_NEAR 260.0f     /* his figure on the fort: only while Redbeard is this close */

#define GOV_SHOT 3.0f     /* his pistol: Redbeard's health per hit */
#define GOV_SHOT_CAR 0.6f /* ... and his car's */
#define KING_ARROWS 3     /* the king: this many burning arrows at a time, in a fan */
#define KING_FAN 0.13f    /* ... this far (radians) between them */
#define KING_CD 2.8f      /* his own cannon balls: between two */
#define KING_TURN 1.7f    /* radians a second: his car turns on the spot to point the cannon */
#define KING_HOLD 14.0f   /* stands shooting at most this long, then drives on for KING_REST */
#define KING_REST 6.0f
#define KING_REACH 60.0f
enum { L_GOV, L_KING, NLORD };
static const struct { const char *drv, *name, *beat; int fac, grp; double first; } k_lord[NLORD] = {
    {"gb", "governor", "[CROWN][STAR] YOU BEAT GOVERNOR BROADSIDE!", FAC_ADMIRAL, 0, GOV_FIRST},
    {"rk", "king", "[CROWN][STAR] YOU BEAT THE KING!", FAC_KNIGHT, 11, KING_FIRST},
};
typedef struct {
    int st, ti, last_hp, fig, vis, home_ok, said_atk;
    double t;
    f32 shoot_t, mine_t, quiet_t, say_t, cruise;
    Vec3 home, post;
    f32 post_yaw;
    f32 aim, warn, hold, rest; /* the king: his car turned this far from the road's way, the cannon about to go off, how long he has stood */
    Vec3 sh_a, sh_b[KING_ARROWS];
    f32 sh_t;
    int sh_n;
    int pat, looked, go_guard, again, first, mine_left; /* the fort's / the castle's patrol car; ... (go_guard: into it as soon as nobody is near) */
    VoiceSet *say, *atk, *hit;
} Lord;
static Lord g_l[NLORD] = {{.ti = -1, .fig = -1, .vis = -1, .pat = -1}, {.ti = -1, .fig = -1, .vis = -1, .pat = -1}};
static struct {
    struct { Vec3 p; f32 t; int own; } mine[MAX_MINE];
    f32 own_cd, own_t; /* own_t: Redbeard's own burning arrows in the air */
    Vec3 own_a, own_b[KING_ARROWS];
    Model *m_mine, *m_light, *m_crown;
} M;
#define KIND(L) ((int)((L) - g_l))
#define NAME(L) k_lord[KIND(L)].name

static void say(Play *p, VoiceSet *v, Vec3 at) {
    f32 d = v3_dist_xz(at, p->me);
    if (d > GOV_SAY_R) return;
    const Sound *s = v ? vb_pick(v, (u32)(p->now * 977.0) + (u32)p->frame) : NULL;
    if (s) speech_say(p->sfx, s, 2.2f * (1.0f - d / GOV_SAY_R), 1.0f, play_pan_of(p, at), -1, 1);
}

static void lord_init(Lord *L, const World *w) {
    int king = KIND(L) == L_KING;
    L->st = GV_WAIT, L->ti = -1, L->fig = -1, L->sh_t = 0;
    L->aim = L->warn = L->hold = L->rest = 0, L->pat = -1, L->looked = L->go_guard = L->again = L->mine_left = 0, L->first = 1;
    L->vis = carvis_find(k_lord[KIND(L)].drv);
    L->home_ok = w->fort_on, L->home = w->fort_c, L->post = w->gov_post, L->post_yaw = w->gov_yaw;
    if (king) { /* (the castle's yard, where his car drives) */
        L->home_ok = 0;
        for (int k = 0; k < w->npatrol; k++) if (w->patrol_grp[k] == k_lord[L_KING].grp) L->home_ok = 1, L->home = L->post = w->patrol_c[k];
    } else { /* (stood on the roof's top - the guard house's height is a guess in gen/buildings.c) */
        GroundHit g;
        if (L->home_ok && world_ground(w, L->post.x, L->post.z, L->post.y + 8.0f, &g) && g.y > L->post.y - 3.0f) L->post.y = g.y;
    }
    if (L->home_ok) { /* his way home ends on the road nearest it (the fort is 60 across: traffic_goto looks within 65) */
        Vec3 c = L->home;
        f32 bd = 220.0f * 220.0f;
        int bg = -1;
        for (int g = 0; g < w->nlane; g++) {
            int r = 0;
            for (int k = 0; k < w->nlroad; k++) if (g >= w->lroad[k].first && g < w->lroad[k].first + w->lroad[k].n) r = k;
            Vec3 d = v3_sub(w->lane[g], c);
            f32 dd = d.x * d.x + d.z * d.z;
            if (r != w->ip_lroad && dd < bd && fabsf(d.y) < 20.0f) bd = dd, bg = g;
        }
        if (bg >= 0) L->home = w->lane[bg];
        else L->home_ok = 0;
    }
    const char *f = plat_getenv(king ? "BRW_KING" : "BRW_GOV"); /* test: his car out after this many seconds */
    L->t = f ? atof(f) : k_lord[KIND(L)].first;
    LOG("%s: car %d, home %s (%.0f %.0f), figure at %.0f %.1f %.0f", NAME(L), L->vis, L->home_ok ? king ? "the castle" : "the fort" : "none", L->home.x, L->home.z, L->post.x, L->post.y, L->post.z);
}

void governor_init(Arena *a, const World *w) {
    for (int k = 0; k < NLORD; k++) lord_init(&g_l[k], w);
    g_l[L_GOV].say = vb_set("voices_tts/gov_%d.bra", 2);
    g_l[L_GOV].atk = vb_set("voices_tts/gova_%d.bra", 1);
    g_l[L_GOV].hit = vb_set("voices_tts/govh_%d.bra", 1);
    M.own_cd = M.own_t = 0;
    for (int k = 0; k < MAX_MINE; k++) M.mine[k].t = -1;
    MeshBuilder mb;
    if (!M.m_mine && mb_begin(&mb, a, 2.0f)) { /* a squat dark-green drum with a grey lid */
        mb_box(&mb, v3(-1.5f, 0, -1.0f), v3(1.5f, 0.6f, 1.0f), 0x34402c);
        mb_box(&mb, v3(-1.0f, 0, -1.5f), v3(1.0f, 0.6f, 1.5f), 0x2c3826);
        mb_box(&mb, v3(-1.0f, 0.6f, -1.0f), v3(1.0f, 0.85f, 1.0f), 0x7a7a74);
        for (int k = 0; k < 4; k++) { /* horns */
            f32 x = k & 1 ? 1.15f : -1.15f, z = k & 2 ? 1.15f : -1.15f;
            mb_box(&mb, v3(x - 0.13f, 0.4f, z - 0.13f), v3(x + 0.13f, 1.0f, z + 0.13f), 0xd8b030);
        }
        M.m_mine = mb_finish(&mb, "gov mine");
    }
    if (!M.m_light && mb_begin(&mb, a, 1.0f)) { /* its blinking red light */
        mb_box(&mb, v3(-0.42f, 0.85f, -0.42f), v3(0.42f, 1.4f, 0.42f), 0xff2010);
        M.m_light = mb_finish(&mb, "gov mine light");
    }
    if (!M.m_crown && mb_begin(&mb, a, 4.0f)) { /* the gold crown turning over his car */
        for (int k = 0; k < 4; k++) {
            int zx = k & 1;
            f32 s = k & 2 ? 0.8f : -0.8f;
            mb_box(&mb, zx ? v3(s - 0.1f, 0, -0.9f) : v3(-0.9f, 0, s - 0.1f), zx ? v3(s + 0.1f, 0.55f, 0.9f) : v3(0.9f, 0.55f, s + 0.1f), 0xf2c020);
            for (int j = -1; j <= 1; j++) {
                f32 q = 0.7f * (f32)j;
                Vec3 c = zx ? v3(s, 0, q) : v3(q, 0, s);
                mb_box(&mb, v3(c.x - 0.14f, 0.55f, c.z - 0.14f), v3(c.x + 0.14f, j ? 1.0f : 1.25f, c.z + 0.14f), j ? 0xf2c020 : 0xe02828);
            }
        }
        M.m_crown = mb_finish(&mb, "gov crown");
    }
}

/* one ordinary traffic car well away from him becomes the governor's / the king's */
static int make_car(Play *p, Lord *L) {
    Traffic *t = p->traffic;
    const World *w = p->w;
    int near = plat_getenv("BRW_GOV_NEAR") != NULL;
    for (int i = 0; i < t->n; i++) {
        TrafficCar *c = &t->cars[i];
        if (!c->active || !c->on_lane || c->patrol || c->driver || c->shot || c->burn_t > 0 || c->frozen_t > 0 || c->amb || c->gov || c->tank || c->resc || c->taxi || c->goal_on) continue;
        if (c->road == w->ip_lroad || c->model == t->cr_model || (!near && v3_dist_xz(c->pos, p->me) < 170.0f)) continue;
        if (near && !traffic_place_near(t, w, i, p->me, 35.0f, 80.0f, p->cam_fwd)) continue;
        c->civ = (s16)(c->model + 1), c->gov = (u8)(KIND(L) + 1), c->model = L->vis, c->hp = GOV_HP;
        L->cruise = c->cruise;
        return i;
    }
    return -1;
}

static void fig_off(Peds *ps, Lord *L) {
    if (L->fig >= 0 && ps->p[L->fig].active && ps->p[L->fig].guide) ps->p[L->fig].active = 0;
    L->fig = -1;
}

static void drop_mine(Vec3 at, int own) {
    int k = 0;
    for (int j = 1; j < MAX_MINE; j++) if (M.mine[j].t > M.mine[k].t) k = j; /* (the oldest ...) */
    for (int j = 0; j < MAX_MINE; j++) if (M.mine[j].t < 0) { k = j; break; } /* (... unless one is free) */
    M.mine[k].p = at, M.mine[k].t = 0, M.mine[k].own = own;
}

static void blast(Play *p, Vec3 at, int own) {
    Combat *c = p->cmb;
    PlayerState *pl = p->pl;
    const f32 R = own ? OWN_BLAST : MINE_BLAST;
    combat_explode_big(c, at, own ? 1.8f : 1.0f);
    f32 d = v3_dist_xz(at, p->me), near = CLAMP(1.0f - d / 160.0f, 0.1f, 1.0f);
    if (p->sfx->boom) snd_play(p->sfx->boom, (own ? 1.0f : 0.9f) * near, own ? 0.7f : 0.9f, play_pan_of(p, at), 0);
    if (!own && d < MINE_BLAST && fabsf(p->me.y - at.y) < 5.0f && c->dead_t <= 0) {
        if (pl->in_car) {
            c->car_hp -= 0.35f * c->car_max, c->car_hurt_t = 0.4f;
            pl->car.vy = MAX(pl->car.vy, 14.0f), pl->car.on_ground = 0; /* (up it goes) */
        } else combat_damage(c, 3.0f + 5.0f * (1.0f - d / MINE_BLAST));
        combat_kick(c, 0.6f, 0.7f, 0.3f);
    }
    Peds *ps = p->peds;
    peds_area_src = 1, peds_npc_src = !own;
    for (int k = 0; k < MAX_PEDS; k++) {
        Ped *o = &ps->p[k];
        Vec3 dd = v3_sub(o->a.pos, at);
        f32 dl = sqrtf(dd.x * dd.x + dd.z * dd.z) + 1e-3f;
        if (o->active && o->state != PED_DEAD && !o->guide && !(own && peds_loyal(ps, k)) && dl < R - 1.0f && fabsf(dd.y) < 5.0f)
            for (int n = 0; n < (own ? 2 : 1) && o->active && o->state != PED_DEAD; n++) /* (his: a boss takes two blasts' worth) */
                peds_hurt(ps, k, 99, v3(dd.x / dl, 0, dd.z / dl), own ? 34.0f : 24.0f);
    }
    peds_area_src = 0, peds_npc_src = 0;
    if (own) { /* Redbeard's own: the cars over it go up too */
        for (int k = 0; p->traffic && k < p->traffic->n; k++) {
            TrafficCar *tc = &p->traffic->cars[k];
            if (tc->active && fabsf(tc->pos.y - at.y) < 6.0f && v3_dist_xz(tc->pos, at) < R) {
                if (tc->gov) tc->hp -= 5;
                else traffic_wreck(tc);
                tc->hero_hit = 1;
            }
        }
        police_blast(at, R);
        race_blast(at);
    }
    smash_signs(ps, at, at, R, v3(0, 0.5f, 0), 25.0f);
    LOG("governor: a mine blew up at %.0f %.1f %.0f (Redbeard %.1f away)", at.x, at.y, at.z, d);
}

static void mines_update(Play *p, f32 dt) { /* (only Redbeard and his pirates set them off - the traffic queueing behind him did every one) */
    for (int k = 0; k < MAX_MINE; k++) {
        if (M.mine[k].t < 0) continue;
        M.mine[k].t += dt;
        if (M.mine[k].t > (M.mine[k].own ? OWN_LIFE : MINE_LIFE)) { M.mine[k].t = -1; continue; }
        if (M.mine[k].t < MINE_ARM) continue;
        Vec3 at = M.mine[k].p;
        f32 r = p->pl->in_car ? MINE_R + 1.6f : MINE_R;
        int own = M.mine[k].own, boom = !own && !peds_pal_fac(FAC_ADMIRAL) && v3_dist_xz(at, p->me) < r && fabsf(p->me.y - at.y) < 4.0f;
        if (own && race_near(at, MINE_R + 1.6f + OWN_R)) boom = 1; /* (in the race: the others) */
        for (int i = 0; own && p->traffic && i < p->traffic->n && !boom; i++) { /* his: any car, anyone who is after him */
            const TrafficCar *tc = &p->traffic->cars[i];
            boom = tc->active && fabsf(tc->pos.y - at.y) < 6.0f && v3_dist_xz(tc->pos, at) < MINE_R + 1.6f + OWN_R;
        }
        for (int i = 0; i < MAX_STREET && !boom; i++) {
            const Ped *o = &p->peds->p[i];
            boom = o->active && o->state == PED_WALK && (own ? !peds_loyal(p->peds, i) && (o->hostile || o->shadow || o->army || o->cop) : peds_loyal(p->peds, i)) && v3_dist_xz(o->a.pos, at) < MINE_R * 0.8f + (own ? OWN_R : 0.0f) && fabsf(o->a.pos.y - at.y) < 4.0f;
        }
        if (boom) M.mine[k].t = -1, blast(p, at, own);
    }
}

/* a fan of burning arrows from a towards b: each flies to the first wall in its way; b[] = where they end */
static void fan(const World *w, Combat *c, Vec3 a, Vec3 to, f32 reach, Vec3 *b) {
    Vec3 d = v3_sub(to, a);
    for (int k = 0; k < KING_ARROWS; k++) {
        f32 q = KING_FAN * ((f32)k - 0.5f * (KING_ARROWS - 1)), cs = cosf(q), sn = sinf(q), l = v3_len(d) + 1e-3f, r;
        Vec3 e = v3_add(a, v3_scale(v3(d.x * cs - d.z * sn, d.y, d.x * sn + d.z * cs), MAX(reach, l) / l));
        r = world_raycast(w, a, e);
        b[k] = v3_add(a, v3_scale(v3_sub(e, a), MIN(r, 1.0f)));
        combat_arrow(c, a, b[k]);
    }
}
static f32 seg_dist(Vec3 a, Vec3 b, Vec3 q) {
    Vec3 d = v3_sub(b, a), e = v3_sub(q, a);
    return v3_len(v3_sub(e, v3_scale(d, CLAMP(v3_dot(e, d) / (v3_dot(d, d) + 1e-3f), 0.0f, 1.0f))));
}
/* who to shoot at: Redbeard, else the nearest of his pirates in sight (Redbeard in his gang's
 * clothes: whoever is after him instead) */
static int pick(Play *p, const Lord *L, const TrafficCar *c, Vec3 *at) { /* -1: Redbeard, >= 0: this ped, -2: nobody in sight */
    int pal = peds_pal_fac(k_lord[KIND(L)].fac);
    const World *w = p->w;
    Vec3 from = v3_add(c->pos, v3(0, 4.6f, 0));
    int tgt = -2;
    Vec3 to = v3(0, 0, 0);
    f32 dh = v3_dist_xz(c->pos, p->me);
    if (!pal && dh < GOV_SEE && fabsf(p->me.y - c->pos.y) < 10.0f && p->cmb->dead_t <= 0 && p->have_hero) {
        to = v3_add(p->me, v3(0, p->pl->in_car ? 2.6f : 2.6f, 0));
        if (world_raycast(w, from, to) >= 0.98f) tgt = -1;
    }
    if (tgt == -2) {
        f32 bd = GOV_SEE * GOV_SEE;
        for (int i = 0; i < MAX_STREET; i++) {
            const Ped *o = &p->peds->p[i];
            if (!o->active || o->state != PED_WALK || !(pal ? peds_dislikes(p->peds, i) : peds_loyal(p->peds, i))) continue;
            Vec3 d = v3_sub(o->a.pos, c->pos);
            f32 dd = d.x * d.x + d.z * d.z;
            if (dd < bd && fabsf(d.y) < 10.0f && world_raycast(w, from, v3_add(o->a.pos, v3(0, 2.6f, 0))) >= 0.98f) bd = dd, tgt = i;
        }
        if (tgt >= 0) to = v3_add(p->peds->p[tgt].a.pos, v3(0, 2.6f, 0));
    }
    *at = to;
    return tgt;
}

/* the king stops, turns his car to him and fires the cannon on it, straight ahead: a ball that can be dodged */
static void king_cannon(Play *p, Lord *L, TrafficCar *c, int may, f32 dt) {
    Vec3 to = v3(0, 0, 0);
    int tgt = may && !p->peds->hero_safe && (L->rest -= dt) <= 0 ? pick(p, L, c, &to) : -2;
    f32 want = 0;
    L->shoot_t -= dt;
    if (tgt != -2) {
        want = military_wrap(atan2f(to.z - c->pos.z, to.x - c->pos.x) - atan2f(c->fwd.z, c->fwd.x));
        c->stun = MAX(c->stun, 0.15f);
        if ((L->hold += dt) > KING_HOLD) L->hold = 0, L->rest = KING_REST;
    } else L->hold = MAX(0.0f, L->hold - dt), L->warn = 0;
    f32 diff = military_wrap(want - L->aim);
    if (L->aim != 0 || want != 0) {
        L->aim = tgt == -2 && fabsf(L->aim) < KING_TURN * dt ? 0.0f : military_wrap(L->aim + CLAMP(diff, -KING_TURN * dt, KING_TURN * dt));
        c->byaw = L->aim, c->bspin = 0;
    }
    if (tgt == -2) return;
    f32 yaw = atan2f(c->fwd.z, c->fwd.x) + L->aim, dl = MAX(v3_dist_xz(to, c->pos) - 5.0f, 5.0f);
    Vec3 dir = v3(cosf(yaw), 0, sinf(yaw)), from = v3_add(c->pos, v3_add(v3_scale(dir, 5.0f), v3(0, 3.0f, 0)));
    if (L->warn > 0) {
        L->sh_a = from; /* (the muzzle glows: lord_draw) */
        if ((L->warn -= dt) > 0) return;
        L->warn = 0, L->shoot_t = KING_CD;
        dir.y = CLAMP((to.y - 1.0f - from.y) / dl, -0.45f, 0.45f);
        military_ball(p, from, v3_norm(dir));
        if (!L->said_atk && p->sfx->nvo[VG_KNG][1]) L->said_atk = 1, say(p, p->sfx->vo[VG_KNG][1], from);
        if (TESTENV("BRW_LOGGOV")) LOG("king: fires his cannon at %s, %.0f away", tgt == -1 ? "Redbeard" : "someone", dl);
    } else if (L->shoot_t <= 0 && fabsf(diff) < 0.1f) L->warn = 0.45f;
}

/* the governor's pistol */
static void shoot(Play *p, Lord *L, TrafficCar *c, f32 dt) {
    if ((L->shoot_t -= dt) > 0 || p->peds->hero_safe) return;
    Vec3 to, from = v3_add(c->pos, v3(0, 4.6f, 0));
    int tgt = pick(p, L, c, &to);
    f32 dh = v3_dist_xz(c->pos, p->me);
    if (tgt == -2) { L->shoot_t = 0.4f; return; } /* (nobody in sight: look again soon) */
    L->shoot_t = GOV_SHOOT_CD;
    int hit = play_rnd(0.0f, 1.0f) < 0.4f;
    Vec3 aim = hit ? to : v3_add(to, v3(play_rnd(-3.0f, 3.0f), play_rnd(-0.5f, 2.0f), play_rnd(-3.0f, 3.0f)));
    combat_tracer(p->cmb, from, aim);
    L->sh_a = from, L->sh_b[0] = aim, L->sh_n = 1, L->sh_t = SHOT_T;
    f32 near = CLAMP(1.0f - dh / 90.0f, 0.1f, 1.0f);
    if (p->sfx->shot) snd_play(p->sfx->shot, 1.0f * near, 1.25f, play_pan_of(p, from), 0);
    if (!L->said_atk) L->said_atk = 1, say(p, L->atk, c->pos);
    if (TESTENV("BRW_LOGGOV")) LOG("governor: shoots at %s (hit %d)", tgt == -1 ? "Redbeard" : "a pirate", hit);
    if (!hit) return;
    if (tgt == -1) {
        if (p->pl->in_car) p->cmb->car_hp -= GOV_SHOT_CAR, p->cmb->car_hurt_t = 0.3f;
        else combat_damage(p->cmb, GOV_SHOT);
    } else {
        Vec3 d = v3_sub(p->peds->p[tgt].a.pos, c->pos);
        d.y = 0;
        peds_npc_src = 1;
        peds_hurt(p->peds, tgt, 1, v3_norm(d), 6.0f);
        peds_npc_src = 0;
    }
}

/* any other traffic car that still looks like his (taken over, sunk, put back on the road ...) is an ordinary one again */
static void one_only(Play *p, const Lord *L) {
    Traffic *t = p->traffic;
    for (int i = 0; L->vis >= 0 && i < t->n; i++) {
        TrafficCar *c = &t->cars[i];
        if (!c->active || c->model != L->vis || (i == L->ti && c->gov == KIND(L) + 1)) continue;
        if (i == L->pat && !L->looked) continue; /* (the start: about to be his) */
        LOG("%s: a second car like his (traffic %d, patrol %d) - gone", NAME(L), i, c->patrol);
        c->gov = 0;
        if (c->patrol) c->active = 0;
        else if (c->civ) c->model = c->civ - 1, c->civ = 0;
        else c->active = 0;
    }
}

static void lord_update(Play *p, Lord *L, f32 dt) {
    Traffic *t = p->traffic;
    Peds *ps = p->peds;
    int king = KIND(L) == L_KING;
    if (L->vis < 0 || !L->home_ok) return;
    if (king) L->say = p->sfx->nvo[VG_KNG][0] ? p->sfx->vo[VG_KNG][0] : NULL, L->hit = p->sfx->nvo[VG_KNG][1] ? p->sfx->vo[VG_KNG][1] : NULL;
    L->sh_t -= dt;
    /* his figure on the guard house's roof, while his car is not out (and Redbeard near enough to see it) */
    int want_fig = !king && L->st == GV_WAIT && v3_dist_xz(L->post, p->me) < FIG_NEAR;
    if (L->fig >= 0 && (!ps->p[L->fig].active || !ps->p[L->fig].guide)) L->fig = -1;
    if (!want_fig) fig_off(ps, L);
    else if (L->fig < 0 && (p->frame % 30) == 0) {
        L->fig = peds_spawn_guide(ps, "gb", L->post, L->post_yaw);
        if (L->fig >= 0) LOG("governor: on the fort's roof (ped %d)", L->fig);
    }
    if (L->fig >= 0 && TESTENV("BRW_LOGGOV") && p->frame % 60 == 0) LOG("governor: figure at %.1f %.1f %.1f state %d", ps->p[L->fig].a.pos.x, ps->p[L->fig].a.pos.y, ps->p[L->fig].a.pos.z, ps->p[L->fig].state);
    if (L->pat < 0 && !L->looked) { /* the fort's patrol car (traffic_add_patrols): his */
        L->looked = 1;
        for (int i = 0; i < t->n; i++) if (t->cars[i].patrol && p->w->patrol_grp[t->cars[i].patrol - 1] == k_lord[KIND(L)].grp) L->pat = i;
        if (L->pat >= 0) t->cars[L->pat].active = 0;
        if (king ? !TESTENV("BRW_KING") : !TESTENV("BRW_GOV") && !TESTENV("BRW_GOV_ROOF")) L->go_guard = 1; /* (from the start of the game: there already) */
    }
    if (L->st == GV_WAIT) {
        if (L->go_guard && L->pat >= 0) {
            TrafficCar *c = &t->cars[L->pat];
            if (L->first || v3_dist_xz(L->post, p->me) > 200.0f || L->t < -60.0) { /* (not out of thin air in front of him) */
                fig_off(ps, L);
                c->active = 1, c->gov = (u8)(KIND(L) + 1), c->hp = GOV_HP, c->model = L->vis;
                c->boff = c->bvel = v3(0, 0, 0), c->byaw = c->bspin = 0, c->stun = 0, c->waited = 0, c->burn_t = 0, c->frozen_t = 0;
                L->ti = L->pat, L->st = GV_GUARD, L->last_hp = c->hp, L->shoot_t = 2.0f, L->said_atk = 0, L->mine_left = 0;
                if (!L->first) L->t = GOV_GUARD;
                L->first = 0, L->go_guard = 0;
                LOG(king ? "king: drives in the castle yard (traffic %d)" : "governor: drives round the fort (traffic %d)", L->pat);
                return;
            }
        }
        if ((L->t -= dt) > 0) return;
        if (L->again && L->pat >= 0 && !L->go_guard) { L->again = 0, L->go_guard = 1, L->t = 0; return; }
        if (L->go_guard) return; /* (Redbeard right there: a little later) */
        int i = make_car(p, L);
        if (i < 0) { L->t = 3.0; return; }
        fig_off(ps, L);
        L->ti = i, L->st = GV_ROAM, L->last_hp = t->cars[i].hp, L->shoot_t = 2.0f, L->say_t = 4.0f, L->said_atk = 0;
        LOG("%s: out in his car (traffic %d at %.0f %.0f, %.0f away)", NAME(L), i, t->cars[i].pos.x, t->cars[i].pos.z, v3_dist_xz(t->cars[i].pos, p->me));
        return;
    }
    if (L->ti < 0 || L->ti >= t->n || t->cars[L->ti].gov != KIND(L) + 1 || !t->cars[L->ti].active) { /* gone some other way (blown: governor_blown) */
        if (L->ti >= 0 && L->ti < t->n && t->cars[L->ti].gov == KIND(L) + 1) t->cars[L->ti].gov = 0;
        L->st = GV_WAIT, L->t = GOV_AGAIN, L->ti = -1, L->again = 1;
        return;
    }
    TrafficCar *c = &t->cars[L->ti];
    const char *th = king ? TESTENV("BRW_KING_HIT") : TESTENV("BRW_GOV_HIT"); /* test */
    if (th && p->frame == atoi(th)) c->hp--, LOG("%s test: his car hit", NAME(L));
    if (TESTENV("BRW_LOGGOV") && p->frame % 300 == 0) LOG("%s: state %d at %.0f %.0f road %d v %.1f goal %d arrived %d", NAME(L), L->st, c->pos.x, c->pos.z, c->road, c->speed, c->goal_on, c->arrived);
    if (king && TESTENV("BRW_KING_FACE") && p->frame == atoi(TESTENV("BRW_KING_FACE"))) /* test: Redbeard beside his car */
        p->pl->hero.pos = v3_add(c->pos, v3_add(v3_scale(c->fwd, 12.0f), v3(-c->fwd.z * 22.0f, 2.0f, c->fwd.x * 22.0f)));
    int hit = c->hp < L->last_hp;
    L->last_hp = c->hp;
    if (hit) L->quiet_t = 0;
    if (hit && v3_dist_xz(c->pos, p->me) < 90.0f) peds_fac_grudge(k_lord[KIND(L)].fac);
    if (v3_dist_xz(c->pos, p->me) < GOV_SAY_R * 1.5f) { if (L->say) vb_urgent(L->say); if (L->atk) vb_urgent(L->atk); if (L->hit) vb_urgent(L->hit); } /* (his lines ready) */
    if ((L->say_t -= dt) <= 0) { L->say_t = play_rnd(14.0f, 24.0f); if (L->st == GV_ROAM) say(p, L->say, c->pos); }
    if (king) king_cannon(p, L, c, L->st != GV_FLEE, dt);
    switch (L->st) {
    case GV_GUARD:
        if (!king) shoot(p, L, c, dt);
        if (hit) say(p, L->hit, c->pos), L->mine_left = king ? 0 : 6, L->mine_t = 0.4f; /* (hit at the fort: a few mines behind him) */
        if (L->mine_left > 0 && c->speed > 3.0f && (L->mine_t -= dt) <= 0) L->mine_left--, L->mine_t = GOV_MINE_EVERY, drop_mine(v3_sub(c->pos, v3_scale(c->fwd, 7.0f)), 0);
        if ((L->t -= dt) <= 0 && v3_dist_xz(c->pos, p->me) > 220.0f && L->mine_left <= 0) { /* out on the roads (nobody sees him change) */
            int i = make_car(p, L);
            if (i < 0) { L->t = 3.0; break; }
            t->cars[i].hp = c->hp;
            c->active = 0, c->gov = 0;
            L->ti = i, L->st = GV_ROAM, L->last_hp = t->cars[i].hp, L->shoot_t = 2.0f, L->say_t = 4.0f, L->said_atk = 0;
            LOG("%s: from the fort out on the roads (traffic %d at %.0f %.0f)", NAME(L), i, t->cars[i].pos.x, t->cars[i].pos.z);
        }
        break;
    case GV_ROAM:
        if (!king) shoot(p, L, c, dt);
        if (hit) { /* hit: off home, slowly, by the roads */
            say(p, L->hit, c->pos);
            c->cruise = GOV_FLEE_CRUISE;
            int ok = traffic_goto(t, p->w, L->ti, L->home);
            L->st = GV_FLEE, L->mine_t = 0.6f, L->quiet_t = 0;
            LOG("%s: hit (hp %d) - home to %s %s", NAME(L), c->hp, king ? "the castle" : "the fort", ok ? "by road" : "(no road: drives on)");
        }
        break;
    case GV_FLEE:
        if (!king && c->speed > 3.0f && (L->mine_t -= dt) <= 0) {
            L->mine_t = GOV_MINE_EVERY;
            drop_mine(v3_sub(c->pos, v3_scale(c->fwd, 7.0f)), 0);
        }
        if (!c->goal_on) { /* (no way home by road: a while on, then as before) */
            if ((L->quiet_t += dt) > GOV_QUIET * 0.5f) L->st = GV_ROAM, c->cruise = L->cruise, L->said_atk = 0;
        } else if (c->arrived) {
            L->st = GV_HOME, L->quiet_t = 0;
            LOG("%s: home at %s", NAME(L), king ? "the castle" : "the fort");
        }
        break;
    case GV_HOME:
        if (!king) shoot(p, L, c, dt);
        if ((L->quiet_t += dt) > GOV_QUIET) {
            traffic_goal_off(t, L->ti);
            c->cruise = L->cruise;
            L->st = GV_ROAM, L->said_atk = 0;
            LOG("%s: out again", NAME(L));
        }
        break;
    }
}

void governor_update(Play *p, f32 dt) {
    if (!p->traffic) return;
    mines_update(p, dt);
    M.own_cd -= dt, M.own_t -= dt;
    for (int k = 0; k < NLORD; k++) one_only(p, &g_l[k]), lord_update(p, &g_l[k], dt);
}

int governor_patrol(int grp) { return grp == k_lord[L_GOV].grp || grp == k_lord[L_KING].grp; }

void governor_blown(Combat *c, Vec3 at, int gov) {
    Lord *L = &g_l[CLAMP(gov - 1, 0, NLORD - 1)];
    L->again = 1;
    combat_drop_gold(c, at, GOV_GOLD);
    snprintf(c->msg, sizeof c->msg, "%s", k_lord[KIND(L)].beat);
    c->msg_t = 5.0f;
    L->st = GV_WAIT, L->t = GOV_AGAIN, L->ti = -1;
    LOG("%s: his car blew up at %.0f %.0f", NAME(L), at.x, at.z);
}

void governor_hijacked(Peds *ps, Traffic *t, int ti, Vec3 out) {
    if (ti < 0 || ti >= t->n || !t->cars[ti].gov) return;
    Lord *L = &g_l[CLAMP(t->cars[ti].gov - 1, 0, NLORD - 1)];
    t->cars[ti].gov = 0, t->cars[ti].goal_on = t->cars[ti].arrived = 0;
    Vec3 side = v3_sub(out, t->cars[ti].pos);
    side.y = 0;
    int pi = peds_angry_driver(ps, out, v3_norm(side), k_lord[KIND(L)].drv, 1);
    if (pi >= 0) ps->p[pi].brawl_t = 20.0f;
    L->aim = L->warn = L->hold = 0;
    L->again = 1;
    L->st = GV_WAIT, L->t = GOV_AGAIN, L->ti = -1;
    LOG("%s: Redbeard took his car", NAME(L));
}

int governor_is_car(int vis) {
    for (int k = 0; k < NLORD; k++) if (g_l[k].vis >= 0 && vis == g_l[k].vis) return k + 1;
    return 0;
}

int governor_own_arrows(Play *p) {
    const Car *c = &p->pl->car;
    if (M.own_cd > 0 || !p->pl->in_car || governor_is_car(p->pl->vis) != L_KING + 1 || p->pl->heli) return 0;
    M.own_cd = OWN_CD;
    Peds *ps = p->peds;
    Vec3 dir = v3(cosf(c->yaw), 0, -sinf(c->yaw)), a = v3_add(c->pos, v3(dir.x * 3.0f, 3.2f, dir.z * 3.0f)), to = v3_add(a, v3_scale(dir, KING_REACH));
    f32 bd = KING_REACH; /* up / down at whoever is in front */
    for (int i = 0; i < MAX_PEDS + p->traffic->n; i++) {
        int car = i >= MAX_PEDS;
        const Ped *o = car ? NULL : &ps->p[i];
        const TrafficCar *tc = car ? &p->traffic->cars[i - MAX_PEDS] : NULL;
        if (car ? !tc->active : !o->active || o->state == PED_DEAD || o->guide || peds_loyal(ps, i)) continue;
        Vec3 q = v3_sub(v3_add(car ? tc->pos : o->a.pos, v3(0, 2.2f, 0)), a);
        f32 l = sqrtf(q.x * q.x + q.z * q.z) + 1e-3f;
        if (l < bd && l > 3.0f && (q.x * dir.x + q.z * dir.z) / l > 0.97f && fabsf(q.y) < l * 0.4f) bd = l, to = v3_add(a, v3_scale(v3(dir.x * l, q.y, dir.z * l), KING_REACH / l));
    }
    fan(p->w, p->cmb, a, to, KING_REACH, M.own_b);
    M.own_a = a, M.own_t = SHOT_KING;
    int n = 0;
    for (int k = 0; k < KING_ARROWS; k++) { /* each arrow: the first one in its way */
        Vec3 b = M.own_b[k], v = v3_sub(b, a);
        f32 vl = v3_len(v) + 1e-3f, best = vl;
        int hit = -1;
        for (int i = 0; i < MAX_PEDS + p->traffic->n; i++) {
            int car = i >= MAX_PEDS;
            const Ped *o = car ? NULL : &ps->p[i];
            const TrafficCar *tc = car ? &p->traffic->cars[i - MAX_PEDS] : NULL;
            if (car ? !tc->active : !o->active || o->state == PED_DEAD || o->guide || peds_loyal(ps, i)) continue;
            Vec3 q = v3_add(car ? tc->pos : o->a.pos, v3(0, 2.2f, 0));
            f32 s = v3_dot(v3_sub(q, a), v) / vl;
            if (s > 0 && s < best && seg_dist(a, b, q) < (car ? 4.0f : 2.0f)) best = s, hit = i;
        }
        Vec3 at = v3_add(a, v3_scale(v, best / vl));
        if (race_near(at, 4.0f)) race_blast(at);
        if (hit < 0) continue;
        n++;
        if (hit >= MAX_PEDS) p->traffic->cars[hit - MAX_PEDS].hp--, p->traffic->cars[hit - MAX_PEDS].hero_hit = 1;
        else peds_hurt(ps, hit, 2, v3(v.x / vl, 0, v.z / vl), 14.0f);
    }
    if (p->sfx->shot) snd_play(p->sfx->shot, 0.8f, 2.0f, 0, 0);
    LOG("king: Redbeard shoots the burning arrows (%d hit)", n);
    return 1;
}

int governor_own_mine(Play *p) {
    const Car *c = &p->pl->car;
    if (M.own_cd > 0 || !p->pl->in_car || governor_is_car(p->pl->vis) != L_GOV + 1 || p->pl->heli || !c->on_ground) return 0;
    M.own_cd = OWN_CD;
    Vec3 at = v3_sub(c->pos, v3_scale(v3(cosf(c->yaw), 0, -sinf(c->yaw)), 6.5f));
    GroundHit g;
    at.y = world_ground(p->w, at.x, at.z, c->pos.y + 3.0f, &g) ? g.y : c->pos.y;
    drop_mine(at, 1);
    LOG("governor: Redbeard drops a mine at %.0f %.1f %.0f", at.x, at.y, at.z);
    return 1;
}

void governor_car_glow(Vec3 car, f32 now, int king) { /* white; the king's blue */
    f32 pulse = 0.85f + 0.15f * sinf(now * 3.0f);
    void (*glow)(Vec3, f32, f32, f32) = king ? atmos_bglow : atmos_wglow;
    glow(v3_add(car, v3(0, 2.6f, 0)), (king ? 13.0f : 10.5f) * pulse, king ? 1.0f : 0.85f, 260.0f);
    if (king) glow(v3_add(car, v3(0, 3.4f, 0)), 9.0f * pulse, 1.0f, 240.0f);
    glow(v3_add(car, v3(0, 2.2f, 0)), 5.5f * pulse, 1.0f, 200.0f);
}

/* shots in the air: the flash at the muzzle, a burning ball with a tail for each */
static void burning(Vec3 from, const Vec3 *to, int n, f32 k) {
    if (k < 0.5f) atmos_yglow(from, 2.6f, 1.0f, 260.0f);
    for (int j = 0; j < n; j++) {
        Vec3 d = v3_sub(to[j], from), b = v3_add(from, v3_scale(d, k)), a = v3_add(from, v3_scale(d, MAX(0.0f, k - (n > 1 ? 0.18f : 0.35f))));
        atmos_yglow(b, n > 1 ? 1.5f : 1.1f, 1.0f, 260.0f);
        atmos_yglow_line(a, b, 0.3f, 1.0f, 260.0f);
    }
}
static void lord_draw(const Play *p, const Lord *L, f32 t) {
    if (L->st != GV_WAIT && L->ti >= 0 && p->traffic && L->ti < p->traffic->n && p->traffic->cars[L->ti].active && p->traffic->cars[L->ti].gov == KIND(L) + 1) {
        Vec3 c = v3_add(p->traffic->cars[L->ti].pos, p->traffic->cars[L->ti].boff);
        if (v3_dist_xz(c, p->eye) < 280.0f) {
            governor_car_glow(c, t, KIND(L) == L_KING);
            if (L->warn > 0) atmos_yglow(L->sh_a, 1.0f + 5.0f * (0.45f - L->warn), 1.0f, 260.0f);
            if (M.m_crown) {
                f32 cs = cosf(t * 1.6f) * 1.5f, sn = sinf(t * 1.6f) * 1.5f;
                Mat4 cm = {{cs, 0, -sn, 0, 0, 1.5f, 0, 0, sn, 0, cs, 0, c.x, c.y + 8.6f + 0.3f * sinf(t * 2.4f), c.z, 1}};
                r_draw_model(M.m_crown, &cm);
            }
        }
    }
    if (L->sh_t > 0) burning(L->sh_a, L->sh_b, L->sh_n, 1.0f - L->sh_t / SHOT_T);
}

void governor_draw(const Play *p) {
    if (!M.m_mine) return;
    f32 t = (f32)p->now;
    for (int k = 0; k < NLORD; k++) lord_draw(p, &g_l[k], t);
    if (M.own_t > 0) burning(M.own_a, M.own_b, KING_ARROWS, 1.0f - M.own_t / SHOT_KING);
    for (int k = 0; k < MAX_MINE; k++) {
        if (M.mine[k].t < 0 || v3_dist_xz(M.mine[k].p, p->eye) > 250.0f) continue;
        Vec3 q = M.mine[k].p;
        Mat4 m = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, q.x, q.y + 0.05f, q.z, 1}};
        r_draw_model(M.m_mine, &m);
        f32 rate = M.mine[k].t < MINE_ARM ? 1.5f : 4.0f; /* (armed: blinks fast) */
        if (M.m_light && fmodf(t * rate + k * 0.3f, 1.0f) < 0.5f) {
            r_draw_model(M.m_light, &m);
            atmos_rglow(v3_add(q, v3(0, 1.4f, 0)), 4.2f, 1.0f, 240.0f);
            atmos_rpool(q, 6.0f);
        }
    }
}

void governor_hud(const Play *p, int sw, int sh, f32 sc) {
    (void)sh;
    const TrafficCar *c = NULL; /* (the nearer of the two) */
    f32 bd = giga_far(70.0f);
    for (int k = 0; k < NLORD && p->traffic; k++) {
        const Lord *L = &g_l[k];
        if (L->st == GV_WAIT || L->ti < 0 || L->ti >= p->traffic->n || !p->traffic->cars[L->ti].active) continue;
        f32 d = v3_dist_xz(p->traffic->cars[L->ti].pos, p->me);
        if (d < bd) bd = d, c = &p->traffic->cars[L->ti];
    }
    if (!c) return;
    f32 bw = MIN(sw * 0.3f, 150.0f * sc), bh = 5.0f * sc, x = (sw - bw) * 0.5f, y = 52.0f * sc; /* (below the raid flags and the boss bars) */
    f32 k = CLAMP((f32)c->hp / (f32)GOV_HP, 0.0f, 1.0f);
    icon_text_draw("[CROWN]", x - 14.0f * sc, y - 2.5f * sc, sc, 0xffffffff);
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, 0x2060d8ff);
}
