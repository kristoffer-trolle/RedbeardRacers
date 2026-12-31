/* Redbeard's own taxi - see taximode.h */
#include "taximode.h"
#include "army.h"
#include "dragon.h"
#include "icons.h"
#include "keys.h"
#include "lang.h"
#include "race.h"
#include "radio.h"
#include "speech.h"
#include "taxi.h"
#include "carvis.h"
#include "../asset/meshbuild.h"
#include "../asset/shapes.h"
#include "../audio/audio.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROUTE 8192     /* World.lane samples */
#define FAR_OFF 65535
#define STOP_R 15.0f       /* this near the passenger / the stop, nearly standing still */
#define STOP_SPEED 5.0f
#define ZONE_R 7.0f
#define V_REF 34.0f        /* the time for a trip: its length by road at this speed, times SLACK */
#define SLACK_FIRST 2.0f   /* ... a little less for every passenger */
#define SLACK_STEP 0.06f
#define SLACK_LAST 1.5f
#define T_EXTRA 12.0f
#define FAST2 0.45f        /* more than this part of the time left: two gold extra, more than FAST1: one */
#define FAST1 0.2f
#define PAY 1
#define STREAK 5           /* every so many passengers ... */
#define STREAK_PAY 5       /* ... this much on top */
#define REST_T 2.0f
#define SONG_LOOP 8.0f     /* the song goes on from here when it has ended (after its shouted start) */

enum { F_POOP, F_GUN, F_PARTY, F_BURGER, F_BANK, F_POLICE, F_BEACH, F_KING, F_ADMIRAL, NFARES }; /* the special fares */
enum { M_OFF, M_LOOK, M_FETCH, M_BOARD, M_RIDE };
static struct {
    int st, who, last, trips, gold, was_in;
    int fare, fares, since, said; /* the special fare + 1 (0: an ordinary one), how many there were, ordinary trips since, bits: which */
    f32 say_t, fart_t;            /* his line is still to be said (its file may be on its way) */
    f32 t, limit, clock, in_t, look_t;
    int song_on; /* in a taxi, so its song was started */
    Vec3 at, zone;         /* where the passenger waits / is going; the place on the road to stop */
    int walker; f32 walk_t; Vec3 walk_to; /* the one who just got out, on his way to the shop's door */
    int route_n;
    f32 bot_stuck, bot_rev;
} M;
static u16 g_dist[MAX_ROUTE];  /* by road to the goal, from every lane sample */
static Model *g_zone, *g_arrow;
static VoiceSet *g_in, *g_out, *g_fare;

void taximode_voices(void) {
    g_in = vb_set("voices_tts/txi_%d.bra", 1);
    g_out = vb_set("voices_tts/txo_%d.bra", 1);
    g_fare = vb_set("voices_tts/txs_%d.bra", NFARES);
}
void taximode_init(Arena *a) {
    memset(&M, 0, sizeof M);
    M.who = M.last = M.walker = -1;
    MeshBuilder mb;
    if (!g_zone && mb_begin(&mb, a, ZONE_R + 1.0f)) { /* a glowing ring on the road, its wall fading upwards */
        mb.alpha_rgb = 1;
        for (int k = 0; k < 20; k++) {
            f32 a0 = 0.31415927f * (f32)k, a1 = a0 + 0.31415927f, c0 = cosf(a0) * ZONE_R, s0 = sinf(a0) * ZONE_R, c1 = cosf(a1) * ZONE_R, s1 = sinf(a1) * ZONE_R;
            Vec3 q[4] = {v3(c0, 0, s0), v3(c0, 3.0f, s0), v3(c1, 3.0f, s1), v3(c1, 0, s1)}, r[4] = {q[3], q[2], q[1], q[0]};
            const f32 uv[8] = {0};
            const u32 lo = 0xC0F0B428, hi = 0x00F0B428, cq[4] = {lo, hi, hi, lo};
            mb_quad4(&mb, q, uv, cq), mb_quad4(&mb, r, uv, cq);
        }
        g_zone = mb_finish(&mb, "taxi stop");
    }
    if (!g_arrow && mb_begin(&mb, a, 4.0f)) { /* the way to go: along +x, lying down */
        static const f32 sh[4][2] = {{-2.4f, -0.55f}, {0.3f, -0.55f}, {0.3f, 0.55f}, {-2.4f, 0.55f}}, hd[3][2] = {{0.3f, -1.5f}, {2.6f, 0.0f}, {0.3f, 1.5f}};
        sh_prof(&mb, sh, 4, -0.25f, 0.25f, 0xE8B030, 1);
        sh_prof(&mb, hd, 3, -0.25f, 0.25f, 0xE8B030, 1);
        g_arrow = mb_finish(&mb, "taxi arrow");
    }
}

static int in_taxi(const Play *p) { return p->pl->in_car && !p->pl->heli && taxi_vis() >= 0 && p->pl->vis == taxi_vis(); }
static void msg(Play *p, const char *text, f32 t) {
    key_text(p->cmb->msg, (int)sizeof p->cmb->msg, text);
    p->cmb->msg_t = t;
}
static int line(Play *p, VoiceSet *v) { /* the passenger says it (to him: at once) */
    const Sound *s = v ? vb_pick(v, (u32)p->frame) : NULL;
    if (s) speech_say(p->sfx, s, 1.9f, 1.0f, 0, M.who, 1);
    return s != NULL;
}

/* ---- the way there: the road samples as a graph, how far each is from the goal ---- */
static int road_of(const World *w, int g) {
    for (int r = 0; r < w->nlroad; r++) if (g >= w->lroad[r].first && g < w->lroad[r].first + w->lroad[r].n) return r;
    return -1;
}
static int nearest_lane(const World *w, Vec3 q, f32 far, int routed) {
    int b = -1;
    f32 bd = far * far;
    for (int g = 0; g < w->nlane && g < MAX_ROUTE; g++) {
        f32 d = v3_dist2_xz(w->lane[g], q), y = w->lane[g].y - q.y;
        if (fabsf(y) > 14.0f || (routed && g_dist[g] == FAR_OFF)) continue;
        d += y * y;
        if (d < bd) bd = d, b = g;
    }
    return b >= 0 && road_of(w, b) == w->ip_lroad ? -1 : b;
}
/* the samples next to g: along its road and at its junctions */
static int next_to(const World *w, int g, int r, int *out, int max) {
    const __typeof__(w->lroad[0]) *rd = &w->lroad[r];
    int i = g - rd->first, n = 0;
    if (i > 0 || rd->loop) out[n++] = rd->first + (i + rd->n - 1) % rd->n;
    if (i < rd->n - 1 || rd->loop) out[n++] = rd->first + (i + 1) % rd->n;
    for (int e = 0; e < 2; e++) if (i == (e ? rd->n - 1 : 0) && rd->end_road[e] >= 0 && n < max) out[n++] = w->lroad[rd->end_road[e]].first + rd->end_s[e];
    for (int j = 0; j < w->ntj; j++) {
        const __typeof__(w->tj[0]) *t = &w->tj[j];
        const int side = w->lroad[t->side].first + (t->end ? w->lroad[t->side].n - 1 : 0), main_ = w->lroad[t->main].first + t->s;
        if (n < max && g == main_) out[n++] = side;
        if (n < max && g == side) out[n++] = main_;
    }
    return n;
}
static int relax(const World *w, int a, int b) { /* b by way of a */
    if (g_dist[a] == FAR_OFF) return 0;
    f32 d = (f32)g_dist[a] + v3_dist_xz(w->lane[a], w->lane[b]) + 0.5f;
    if (d >= (f32)g_dist[b] || d >= FAR_OFF) return 0;
    g_dist[b] = (u16)d;
    return 1;
}
static void route(const World *w, int goal) {
    for (int g = 0; g < MAX_ROUTE; g++) g_dist[g] = FAR_OFF;
    if (goal < 0 || w->nlane > MAX_ROUTE) return;
    g_dist[goal] = 0;
    for (int again = 1, pass = 0; again && pass < 40; pass++) {
        again = 0;
        for (int r = 0; r < w->nlroad; r++) {
            const __typeof__(w->lroad[0]) *rd = &w->lroad[r];
            int f = rd->first, n = rd->n;
            if (r == w->ip_lroad || n < 2) continue;
            for (int k = 1; k < n; k++) again |= relax(w, f + k - 1, f + k);
            for (int k = n - 1; k > 0; k--) again |= relax(w, f + k, f + k - 1);
            if (rd->loop) again |= relax(w, f, f + n - 1) | relax(w, f + n - 1, f);
            for (int e = 0; e < 2; e++) {
                if (rd->end_road[e] < 0) continue;
                int s = f + (e ? n - 1 : 0), o = w->lroad[rd->end_road[e]].first + rd->end_s[e];
                again |= relax(w, s, o) | relax(w, o, s);
            }
        }
    }
}
/* the point `ahead` along the road towards the goal from q (the goal itself when it is near, or q is far from any road) */
static Vec3 way(const World *w, Vec3 q, f32 ahead) {
    int g = nearest_lane(w, q, 60.0f, 1);
    if (g < 0) return M.zone;
    while (ahead > 0) {
        int nb[16], n = next_to(w, g, road_of(w, g), nb, 16), b = g;
        for (int k = 0; k < n; k++) if (g_dist[nb[k]] < g_dist[b]) b = nb[k];
        if (b == g) return M.zone;
        ahead -= v3_dist_xz(w->lane[g], w->lane[b]) + 0.1f, g = b;
    }
    return w->lane[g];
}
/* the place on the road to stop for q; 0: no road near it */
static int stop_at(const World *w, Vec3 q, f32 far) {
    int g = nearest_lane(w, q, far, 0);
    if (g < 0) return 0;
    f32 d = v3_dist_xz(w->lane[g], q), k = MIN(d, 9.0f) / MAX(d, 0.1f);
    M.zone = v3_add(w->lane[g], v3((q.x - w->lane[g].x) * k, 0, (q.z - w->lane[g].z) * k));
    route(w, g);
    return 1;
}

/* ---- the passengers ---- */
static Vec3 door(const Play *p, Vec3 q) { /* beside the back seat, on the side q is */
    const Car *c = &p->pl->car;
    Vec3 f = car_forward(c), s = v3_cross(f, v3(0, 1, 0));
    f32 k = v3_dot(s, v3_sub(q, c->pos)) >= 0 ? 4.6f : -4.6f;
    return v3_add(c->pos, v3_add(v3_scale(s, k), v3_scale(f, -1.5f)));
}
static void free_ped(Peds *ps, const World *w, int i) {
    Ped *pd = &ps->p[i];
    if (!pd->active || pd->tq != TQ_TAXI) return;
    pd->a.wave = 0, pd->tq = 0;
    peds_rejoin_walk(ps, w, i);
}
static void put_off(Play *p, Vec3 towards) { /* out of the back seat */
    Ped *pd = &p->peds->p[M.who];
    if (!pd->active || !pd->seated) return;
    pd->nohurt = 0;
    pd->a.pos = door(p, towards), pd->a.on_ground = 0, pd->a.sit = 0, pd->seated = 0;
}
static void look_again(Play *p, f32 rest) {
    M.st = M_LOOK, M.t = 0, M.who = -1, M.look_t = rest;
    (void)p;
}
static void stop(Play *p, const char *why) {
    if (M.who >= 0) {
        if (M.st == M_RIDE) {
            put_off(p, M.at);
            p->peds->p[M.who].flee_t = p->cmb->dead_t > 0 || !p->pl->in_car ? 5.0f : 0.0f;
            peds_rejoin_walk(p->peds, p->w, M.who);
        } else free_ped(p->peds, p->w, M.who);
    }
    char t[96], m[160];
    snprintf(t, sizeof t, T("[TAXI] %d PASSENGERS   [GOLD] +%d GOLD"), M.trips, M.gold);
    snprintf(m, sizeof m, "%s%s", why ? T(why) : "", t);
    msg(p, m, 5.0f);
    LOG("taxi mode: over after %d passengers, %d gold (in car %d, car %.0f, dead %.1f, pulled out %d)", M.trips, M.gold, p->pl->in_car, p->cmb->car_hp, p->cmb->dead_t, p->pl->pulled_out);
    M.st = M_OFF, M.who = -1, M.in_t = 0;
}

/* ---- special fares: now and then somebody who must go to one certain place, and says why ---- */
#define FARE_FIRST 2       /* so many ordinary trips before the first special fare, */
#define FARE_GAP 2         /* ... and between two of them */
#define FARE_PAY 3
#define ROYAL_PAY 6        /* the king and the admiral: fetched far away */
#define ROYAL_NEAR 130.0f  /* they stand there once he is this near */
static const struct { const char *icon, *text; } k_fare[NFARES] = { /* (their lines: voices_tts/txs_<n>) */
    {"[TOILET]", "[TOILET][WARN] I NEED TO POOP!"},
    {"[BAZOOKA]", "[BAZOOKA] TO THE GUN SHOP!"},
    {"[NOTE]", "[NOTE][STAR] TO DJ REDBEARD'S PARTY!"},
    {"[BURGER]", "[BURGER] I NEED TEN BURGERS!"},
    {"[SAFE]", "[SAFE][GOLD] TO THE BANK!"},
    {"[POLICE]", "[POLICE][WARN] SOMEBODY STOLE MY TROUSERS!"},
    {"[ISLAND]", "[ISLAND] TO THE BEACH FOR AN ICE CREAM!"},
    {"[CROWN]", "[CROWN][ANCHOR] THE KING IS HAVING TEA WITH THE ADMIRALS!"},
    {"[ANCHOR]", "[ANCHOR][CASTLE] THE ADMIRAL IS VISITING THE KING!"},
};
static int royal(int f) { return f == F_KING || f == F_ADMIRAL; }

/* the places fare f may go to (n: which one); 0: no more. door: q is right in front of the door */
static int fare_place(const World *w, int f, int n, Vec3 *q, int *door) {
    static const s8 shop[NFARES] = {CUST_WC, CUST_GUN, -1, CUST_BURGER, -1, -1, CUST_ICE, -1, -1};
    *door = 0;
    if (shop[f] >= 0) {
        for (int k = 0; k < w->ncustom; k++) if (w->custom[k].kind == shop[f] && !n--) { *q = w->custom[k].front, *door = 1; return 1; }
        return 0;
    }
    if (f == F_PARTY) { /* the club; the party house in town when no road goes near that */
        if (n == 0 && w->dj_on) { *q = w->dj_front; return 1; }
        *q = w->party_c;
        return n == (w->dj_on ? 1 : 0) && w->party_on;
    }
    if (n) return 0;
    if (f == F_BANK) { *q = w->bank_c[0]; return w->bank_on; }
    if (f == F_POLICE) { *q = w->pol_c; return w->pol_c.y != 0; }
    if (f == F_KING) { *q = v3_add(w->fort_c, v3(0, 0, -85.0f)); return w->fort_on; }
    return army_castle(w, q);
}
/* the road sample to stop at for q (0 far off), and on the pavement beside it */
static int fare_kerb(const World *w, Vec3 q, int door, Vec3 *at) {
    int g = door ? nearest_lane(w, q, 60.0f, 1) : -1;
    if (!door) { /* (the castle and the club are up on hills: whatever its height) */
        f32 bd = 130.0f * 130.0f;
        for (int k = 0; k < w->nlane && k < MAX_ROUTE; k++) {
            f32 l = v3_dist2_xz(w->lane[k], q);
            if (l < bd && g_dist[k] != FAR_OFF) bd = l, g = k;
        }
    }
    if (g < 0) return -1;
    f32 d = v3_dist_xz(w->lane[g], q), k = MIN(d, 17.0f) / MAX(d, 0.1f);
    *at = door ? q : v3(w->lane[g].x + (q.x - w->lane[g].x) * k, w->lane[g].y, w->lane[g].z + (q.z - w->lane[g].z) * k);
    return g;
}
static void set_clock(f32 d) {
    f32 slack = MAX(SLACK_LAST, SLACK_FIRST - SLACK_STEP * (f32)M.trips);
    M.limit = M.clock = T_EXTRA + d / V_REF * slack;
}
/* where M.fare is going (g_dist: from here): the nearest of its places that is a real drive away */
static int fare_goal(Play *p) {
    const World *w = p->w;
    int door, best = -1, fallback = 0;
    f32 bd = 1e9f;
    Vec3 q, at, to = v3(0, 0, 0);
    for (int n = 0; fare_place(w, M.fare - 1, n, &q, &door); n++) {
        int g = fare_kerb(w, q, door, &at);
        if (g < 0) continue;
        f32 d = (f32)g_dist[g], off = (d < 120.0f ? 5000.0f - d : d) + (M.fare - 1 == F_PARTY ? 9000.0f * (f32)n : 0.0f);
        if (off < bd) bd = off, best = g, to = at, fallback = n;
    }
    if (best < 0) return 0;
    f32 d = (f32)g_dist[best];
    M.at = to;
    if (!stop_at(w, to, 60.0f)) return 0;
    set_clock(d);
    LOG("taxi mode: special fare %d to place %d at %.0f %.0f, %.0f by road, %.0f s (f%d)", M.fare - 1, fallback, M.at.x, M.at.z, d, M.limit, p->frame);
    return 1;
}
/* time for one? the king and the admiral wait at home, the others are whoever stands near by */
static void next_fare(Play *p) {
    const char *t = TESTENV("BRW_TAXIFARE"); /* test: this one, at once and every time */
    if (M.fare || (!t && M.since < (M.fares ? FARE_GAP : FARE_FIRST))) return;
    if (M.said == (1 << NFARES) - 1) M.said = 0;
    int f = t ? atoi(t) % NFARES : (int)play_rnd(0, NFARES - 0.01f);
    while (!t && (M.said >> f & 1)) f = (f + 1) % NFARES;
    M.said |= 1 << f, M.fare = f + 1;
    vb_only(g_fare, f); /* (his line is read while Redbeard is on his way) */
}
static int fetch_royal(Play *p) {
    const World *w = p->w;
    int door, king = M.fare - 1 == F_KING;
    Vec3 q, at;
    route(w, nearest_lane(w, p->me, 80.0f, 0));
    if (!(king ? army_castle(w, &q) : fare_place(w, F_KING, 0, &q, &door)) || fare_kerb(w, q, 0, &at) < 0 || !stop_at(w, at, 60.0f)) return 0;
    M.who = -1, M.at = at, M.st = M_FETCH, M.t = 0;
    msg(p, king ? "[CROWN][CASTLE] FETCH THE KING AT THE CASTLE!" : "[ANCHOR][TAXI] FETCH THE ADMIRAL AT THE FORT!", 5.0f);
    if (p->sfx->confirm) snd_play(p->sfx->confirm, 0.9f, 1.0f, 0, 0);
    LOG("taxi mode: the %s waits at %.0f %.0f, %.0f away (f%d)", king ? "king" : "admiral", at.x, at.z, v3_dist_xz(at, p->me), p->frame);
    return 1;
}
static void drop_fare(Play *p) { /* the king / the admiral: gone (he comes again when Redbeard is back) */
    if (M.who >= 0) p->peds->p[M.who].active = 0, p->peds->p[M.who].tq = 0;
    M.who = -1;
}

static int find_passenger(Play *p) {
    next_fare(p);
    if (M.fare && royal(M.fare - 1)) {
        if (fetch_royal(p)) return 1;
        M.fare = 0;
    }
    Peds *ps = p->peds;
    const World *w = p->w;
    f32 bd = 1e9f, far = M.t > 6.0f ? 160.0f : 110.0f;
    int best = -1;
    Vec3 f = car_forward(&p->pl->car);
    for (int i = 0; i < MAX_STREET; i++) {
        const Ped *pd = &ps->p[i];
        if (i == M.last || i == M.walker || !peds_calm_walker(ps, i) || pd->tq || pd->talk || pd->buy || pd->hothead || pd->sick_t > 0 || pd->a.dance || pd->big || world_on_beach(w, pd->wi)) continue;
        Vec3 d = v3_sub(pd->a.pos, p->me);
        f32 l = v3_dist_xz(pd->a.pos, p->me);
        if (l < 25.0f || l > far || fabsf(d.y) > 12.0f) continue;
        l = fabsf(l - 55.0f) + (d.x * f.x + d.z * f.z < 0 ? 25.0f : 0.0f); /* (rather ahead of him than behind) */
        if (l < bd && nearest_lane(w, pd->a.pos, 32.0f, 0) >= 0) bd = l, best = i;
    }
    if (best < 0) return 0;
    Vec3 q;
    if (!taxi_kerb(w, ps->p[best].a.pos, &q) || !stop_at(w, q, 40.0f) || nearest_lane(w, p->me, 80.0f, 1) < 0) { M.last = best; return 0; }
    M.who = M.last = best, M.at = q, M.st = M_FETCH, M.t = 0;
    ps->p[best].tq = TQ_TAXI, ps->p[best].goal = q;
    msg(p, "[TAXI][PIRATE] FETCH THE PASSENGER!", 3.0f);
    if (p->sfx->confirm) snd_play(p->sfx->confirm, 0.7f, 1.0f, 0, 0);
    LOG("taxi mode: passenger %d waits at %.0f %.0f, %.0f away (f%d)", best, q.x, q.z, v3_dist_xz(q, p->me), p->frame);
    return 1;
}

/* a shop for him: farther off trip by trip */
static int choose_goal(Play *p) {
    const World *w = p->w;
    route(w, nearest_lane(w, p->me, 80.0f, 0)); /* (how far every place is from here) */
    if (M.fare) {
        if (fare_goal(p)) return 1;
        M.fare = 0;
        route(w, nearest_lane(w, p->me, 80.0f, 0));
    }
    f32 lo = 180.0f + 20.0f * (f32)MIN(M.trips, 12), hi = lo * 1.8f, bd = 1e9f;
    int best = -1;
    for (int n = 0; n < 40 && w->ncustom; n++) {
        int k = (int)play_rnd(0, (f32)w->ncustom - 0.01f), g = nearest_lane(w, w->custom[k].front, 45.0f, 1);
        if (g < 0) continue;
        f32 d = (f32)g_dist[g], off = d < lo ? lo - d : d > hi ? d - hi : 0;
        if (d > 60.0f && off < bd) bd = off, best = k;
        if (bd <= 0) break;
    }
    if (best < 0) return 0;
    M.at = w->custom[best].front;
    if (!stop_at(w, M.at, 45.0f)) return 0;
    int g = nearest_lane(w, p->me, 80.0f, 1);
    if (g < 0) return 0;
    f32 d = (f32)g_dist[g];
    set_clock(d);
    LOG("taxi mode: trip %d to shop %d at %.0f %.0f, %.0f by road, %.0f s (f%d)", M.trips + 1, best, M.at.x, M.at.z, d, M.limit, p->frame);
    return 1;
}
static int pay_of(void) { return !M.fare ? PAY : royal(M.fare - 1) ? ROYAL_PAY : FARE_PAY; }
static int bonus(void) { f32 k = M.clock / M.limit; return k > FAST2 ? 2 : k > FAST1 ? 1 : 0; }

static void arrived(Play *p) {
    int extra = bonus(), pay = pay_of() + extra;
    Ped *pd = &p->peds->p[M.who];
    M.trips++;
    int streak = M.trips % STREAK == 0;
    if (streak) pay += STREAK_PAY;
    M.gold += pay, p->cmb->gold += pay;
    p->cmb->car_hp = p->cmb->car_max; /* (mended at every stop: a long row of trips is not lost to a few bumps) */
    char m[160];
    if (streak) snprintf(m, sizeof m, T("[STAR][STAR] %d PASSENGERS! [GOLD] +%d GOLD"), M.trips, pay);
    else if (extra) snprintf(m, sizeof m, T("[CLOCK][OK] FAST! [GOLD] +%d GOLD"), pay);
    else snprintf(m, sizeof m, T("[OK] THERE! [GOLD] +%d GOLD"), pay);
    msg(p, m, 3.5f);
    if (p->sfx->coin) snd_play(p->sfx->coin, 1.0f, 1.0f, 0, 0);
    if (extra && !M.fare) line(p, g_out);
    if (M.fare) M.fares++, M.since = 0;
    else M.since++;
    LOG("taxi mode: there after %.1f of %.0f s, +%d gold (extra %d%s) (f%d)", M.limit - M.clock, M.limit, pay, extra, streak ? ", streak" : "", p->frame);
    put_off(p, M.at);
    if (M.fare && royal(M.fare - 1)) pd->nohurt = 1; /* (a guest among his enemies) */
    M.fare = 0, M.say_t = 0;
    pd->tq = TQ_TAXI, pd->goal = M.at, pd->goal_yaw = pd->a.yaw;
    M.walker = M.who, M.walk_t = 14.0f, M.walk_to = M.at;
    look_again(p, REST_T);
}

void taximode_input(Play *p, Input *in) {
    if (!in_taxi(p) || p->cmb->dead_t > 0 || p->cmb->in_menu || race_running()) return;
    if (TESTENV("BRW_TAXIMODE") && p->frame == atoi(TESTENV("BRW_TAXIMODE"))) in->pressed |= BTN_TAUNT; /* test: start at this frame */
    if (TESTENV("BRW_TAXIMODE_STOP") && p->frame == atoi(TESTENV("BRW_TAXIMODE_STOP"))) in->pressed |= BTN_TAUNT; /* test: and stop at this one */
    if (in->pressed & BTN_TAUNT) {
        in->pressed &= ~BTN_TAUNT;
        if (M.st == M_OFF) {
            M.trips = M.gold = 0, M.last = -1;
            M.fare = M.fares = M.since = 0;
            look_again(p, 0.3f);
            if (p->sfx->confirm) snd_play(p->sfx->confirm, 0.9f, 1.0f, 0, 0);
            radio_song("taxi_0", SONG_LOOP);
            msg(p, "[TAXI] TAXI MISSIONS!   {TAUNT}: STOP", 3.0f);
            LOG("taxi mode: on (f%d)", p->frame);
        } else {
            if (p->sfx->cancel) snd_play(p->sfx->cancel, 0.8f, 1.0f, 0, 0);
            stop(p, NULL);
        }
    }
    if (TESTENV("BRW_TAXIMODE_BOT") && M.st != M_OFF) { /* test: it drives itself along the arrow */
        const Car *c = &p->pl->car;
        f32 sp = fabsf(c->speed), left = v3_dist_xz(c->pos, M.zone), dt = 1.0f / 60.0f;
        in->triggers = 0, in->lx = in->ly = 0;
        if (p->frame % 240 == 0) LOG("taxi bot: state %d at %.0f %.1f %.0f speed %.0f, stop %.0f %.1f %.0f, %.0f away", M.st, c->pos.x, c->pos.y, c->pos.z, c->speed, M.zone.x, M.zone.y, M.zone.z, left);
        if (M.st != M_FETCH && M.st != M_RIDE) { in->ly = sp > 2.0f ? -0.6f : 0; return; }
        Vec3 t = left < 25.0f ? M.zone : way(p->w, c->pos, 14.0f + 0.35f * sp), f = car_forward(c), s = v3_cross(f, v3(0, 1, 0)), d = v3_sub(t, c->pos);
        if (left >= 25.0f) { f32 l = v3_dist_xz(t, c->pos) + 0.1f; d.x -= d.z / l * 6.0f, d.z += (t.x - c->pos.x) / l * 6.0f; } /* (the right lane) */
        f32 a = atan2f(d.x * s.x + d.z * s.z, d.x * f.x + d.z * f.z), top = MIN(left < 60.0f ? 4.0f + left * 0.5f : 60.0f, 60.0f - 38.0f * MIN(1.0f, fabsf(a)));
        if (left < STOP_R - 4.0f) top = 0;
        M.bot_stuck = sp < 2.0f && top > 6.0f ? M.bot_stuck + dt : 0;
        if (M.bot_stuck > 1.5f) M.bot_rev = 1.3f, M.bot_stuck = 0;
        if ((M.bot_rev -= dt) > 0) { in->ly = -1.0f, in->lx = a > 0 ? -1.0f : 1.0f; return; }
        in->lx = CLAMP(a * 2.5f, -1.0f, 1.0f);
        in->ly = sp < top ? 1.0f : c->speed > top + 4.0f ? -0.8f : 0;
    }
}

void taximode_update(Play *p, f32 dt) {
    Peds *ps = p->peds;
    int on = in_taxi(p);
    if (on && !M.song_on) radio_song("taxi_0", SONG_LOOP); /* every taxi plays its song, missions or not (the radio button: the radio instead) */
    else if (!on && M.song_on) radio_song(NULL, 0);
    M.song_on = on;
    M.in_t = on ? M.in_t + dt : 0;
    if (M.walker >= 0) { /* to the shop's door, then he goes his own way */
        Ped *pd = &ps->p[M.walker];
        if (!pd->active || pd->tq != TQ_TAXI) M.walker = -1;
        else if ((M.walk_t -= dt) <= 0 || v3_dist_xz(pd->a.pos, M.walk_to) < 1.5f) free_ped(ps, p->w, M.walker), M.walker = -1;
    }
    if (M.st == M_OFF) return;
    if (!on || p->cmb->dead_t > 0 || race_running()) { stop(p, NULL); return; }
    M.t += dt;
    Car *c = &p->pl->car;
    if (M.st == M_LOOK) {
        if ((M.look_t -= dt) <= 0) {
            M.look_t = 0.5f;
            if (!find_passenger(p) && M.t > 4.0f && p->cmb->msg_t <= 0) msg(p, "[TAXI][WARN] NOBODY HERE - DRIVE INTO TOWN", 2.0f);
        }
        return;
    }
    if (M.st == M_FETCH && M.who < 0) { /* the king / the admiral: he comes out when the taxi is near */
        f32 l = v3_dist_xz(p->me, M.at);
        if (l < ROYAL_NEAR) M.who = peds_spawn_fare(ps, p->w, M.fare - 1 == F_KING, v3_add(M.at, v3(0, 0.6f, 0)), atan2f(-(p->me.z - M.at.z), p->me.x - M.at.x));
        return;
    }
    Ped *pd = &ps->p[M.who];
    if (!pd->active || pd->state != PED_WALK || pd->hp <= 0 || (M.st == M_RIDE ? !pd->seated : pd->tq != TQ_TAXI)) { /* frightened, shot, gone */
        LOG("taxi mode: lost passenger %d (active %d state %d tq %d)", M.who, pd->active, pd->state, pd->tq);
        if (pd->active) pd->a.wave = 0, pd->tq = 0;
        if (pd->active && M.st == M_RIDE) pd->nohurt = pd->seated = 0, pd->a.sit = 0;
        M.fare = 0;
        look_again(p, 1.0f);
        return;
    }
    f32 d = v3_dist_xz(c->pos, pd->a.pos);
    if (M.st == M_FETCH) {
        pd->goal = M.at, pd->goal_yaw = atan2f(-(c->pos.z - pd->a.pos.z), c->pos.x - pd->a.pos.x);
        pd->a.wave = v3_dist2_xz(pd->a.pos, M.at) < 9.0f ? 1.0f : 0.0f;
        if ((d < STOP_R || v3_dist_xz(c->pos, M.zone) < STOP_R - 3.0f) && fabsf(c->speed) < STOP_SPEED) pd->a.wave = 0, M.st = M_BOARD, M.t = 0;
        else if (d > 220.0f && M.fare && royal(M.fare - 1)) drop_fare(p);
        else if (d > 220.0f) free_ped(ps, p->w, M.who), look_again(p, 0.3f); /* (he drove off: another one) */
    } else if (M.st == M_BOARD) {
        Vec3 at = door(p, pd->a.pos);
        pd->goal = at;
        if (d > STOP_R + 10.0f) { M.st = M_FETCH; return; }
        if (v3_dist_xz(pd->a.pos, at) < 1.8f || (M.t > 5.0f && fabsf(c->speed) < STOP_SPEED)) {
            if (!choose_goal(p)) { free_ped(ps, p->w, M.who), look_again(p, 1.0f); return; }
            pd->tq = 0, pd->seated = 1, pd->a.wave = 0;
            pd->nohurt = 1; /* (safe in the car: a brawl in the street knocked him out of it) */
            M.st = M_RIDE, M.t = 0;
            if (M.fare) msg(p, k_fare[M.fare - 1].text, 5.0f), M.say_t = 4.0f, M.fart_t = 5.0f;
            else line(p, g_in), msg(p, "[CLOCK][TAXI] DRIVE FAST - FOLLOW THE ARROW!", 3.0f);
        }
    } else { /* on the way */
        f32 was = M.clock;
        M.clock -= dt;
        if (M.say_t > 0 && ((M.say_t -= dt) <= 0 || line(p, g_fare))) {
            LOG("taxi mode: special fare %d %s", M.fare - 1, M.say_t > 0 ? "says his line" : g_fare ? "has no line ready" : "has no lines");
            M.say_t = 0;
        }
        if (M.fare - 1 == F_POOP && (M.fart_t -= dt) <= 0) { /* he can hardly hold it */
            M.fart_t = play_rnd(4.0f, 8.0f);
            if (dragon_fart()) snd_play(dragon_fart(), 1.2f, play_rnd(0.8f, 1.15f), 0, 0);
        }
        if (M.clock < 5.0f && (int)M.clock != (int)was && p->sfx->confirm) snd_play(p->sfx->confirm, 0.5f, 1.6f, 0, 0);
        if ((v3_dist_xz(c->pos, M.zone) < STOP_R - 3.0f || v3_dist_xz(c->pos, M.at) < STOP_R) && fabsf(c->speed) < STOP_SPEED) arrived(p);
        else if (M.clock <= 0) {
            LOG("taxi mode: too late, %.0f from the stop (f%d)", v3_dist_xz(c->pos, M.zone), p->frame);
            if (p->sfx->cancel) snd_play(p->sfx->cancel, 1.0f, 0.8f, 0, 0);
            stop(p, "[CLOCK][X] TOO LATE!   ");
        }
    }
}

void taximode_late(Play *p) {
    const CarVis *cv = M.st == M_RIDE && in_taxi(p) ? carvis_get(taxi_vis()) : NULL;
    if (!cv) return;
    Ped *pd = &p->peds->p[M.who];
    if (!pd->active || !pd->seated) return;
    Mat4 m = car_matrix(&p->pl->car);
    pd->a.pos = taxi_back_seat(cv, &m);
    pd->a.sit = 2;
    pd->a.yaw = p->pl->car.yaw;
}

int taximode_cam(const Play *p, Vec3 *eye, Vec3 *at) { /* (test: close to the car while somebody rides) */
    if (M.st != M_RIDE) return 0;
    Vec3 f = car_forward(&p->pl->car), s = v3_cross(f, v3(0, 1, 0));
    *at = v3_add(p->pl->car.pos, v3(0, 3, 0));
    *eye = v3_add(*at, v3_add(v3_scale(s, 13.0f), v3_add(v3_scale(f, 5.0f), v3(0, 5, 0))));
    return 1;
}

void taximode_draw(const Play *p) {
    if ((M.st != M_FETCH && M.st != M_RIDE) || !in_taxi(p)) return;
    const Car *c = &p->pl->car;
    f32 t = (f32)p->now;
    if (M.st == M_FETCH && M.who < 0) combat_marker_big(v3_add(M.zone, v3(0, 2.0f, 0)), t, 2.0f);
    else if (M.st == M_FETCH) combat_marker(v3_add(p->peds->p[M.who].a.pos, v3(0, 0.5f, 0)), t);
    else combat_marker_big(v3_add(M.zone, v3(0, 2.0f, 0)), t, 2.0f);
    if (g_zone) {
        f32 k = 1.0f + 0.06f * sinf(t * 4.0f);
        Mat4 m = {{k, 0, 0, 0, 0, 1, 0, 0, 0, 0, k, 0, M.zone.x, M.zone.y + 0.15f, M.zone.z, 1}};
        r_draw_model(g_zone, &m);
    }
    if (g_arrow) { /* over the taxi: along the road, not through the houses */
        static f32 yaw;
        Vec3 to = way(p->w, c->pos, 38.0f);
        f32 want = atan2f(-(to.z - c->pos.z), to.x - c->pos.x), d = want - yaw;
        while (d > 3.1415927f) d -= 6.2831853f;
        while (d < -3.1415927f) d += 6.2831853f;
        yaw += d * 0.15f;
        /* tipped up towards the camera (what points away from it points up on the screen): lying flat it was hardly seen */
        const f32 k = 1.35f, cs = 0.62f, sn = 0.785f, at = 10.5f + 0.3f * sinf(t * 5.0f);
        Vec3 f = p->cam_fwd, ax[3] = {v3(cosf(yaw), 0, -sinf(yaw)), v3(0, 1, 0), v3(sinf(yaw), 0, cosf(yaw))};
        for (int q = 0; q < 3; q++) {
            f32 l = ax[q].x * f.x + ax[q].z * f.z, u = ax[q].y, l2 = l * cs - u * sn, u2 = l * sn + u * cs;
            ax[q] = v3_scale(v3(ax[q].x + f.x * (l2 - l), u2, ax[q].z + f.z * (l2 - l)), k);
        }
        Mat4 m = {{ax[0].x, ax[0].y, ax[0].z, 0, ax[1].x, ax[1].y, ax[1].z, 0, ax[2].x, ax[2].y, ax[2].z, 0, c->pos.x, c->pos.y + at, c->pos.z, 1}};
        r_draw_model(g_arrow, &m);
    }
}

static void button_line(const char *text, int sw, f32 y, f32 k, f32 sc, u32 rgba) { /* low on the screen: what the button does */
    char buf[160];
    key_text(buf, sizeof buf, text);
    f32 s = sc * k, tw = icon_text_width(buf, s);
    if (tw > sw * 0.94f) s *= sw * 0.94f / tw, tw = sw * 0.94f;
    r_quad2d((sw - tw) * 0.5f - 5 * sc, y - 4 * sc, tw + 10 * sc, 10 * s + 7 * sc, 0, 0, 0, 0, 0, 0x80);
    icon_text_draw(buf, (sw - tw) * 0.5f, y, s, rgba);
}

void taximode_hud(const Play *p, int sw, int sh, f32 sc) {
    if (!in_taxi(p) || race_running() || p->cmb->dead_t > 0) return;
    char buf[160];
    if (M.st == M_OFF) { /* the button that starts it: a while after he got in, then whenever he drives slowly */
        if (M.in_t > 12.0f && fabsf(p->pl->car.speed) > 12.0f) return;
        button_line("[TAXI][GOLD] PRESS {TAUNT}: TAXI MISSIONS", sw, sh * 0.655f, 1.25f, sc, 0xF2CD37ff);
        return;
    }
    button_line("[TAXI][X] PRESS {TAUNT}: STOP THE MISSIONS", sw, sh * 0.83f, 1.0f, sc, 0xffffffff);
    snprintf(buf, sizeof buf, "%s%s[TAXI] %d   [GOLD] %d", M.fare && M.st != M_LOOK && (M.st == M_RIDE || royal(M.fare - 1)) ? k_fare[M.fare - 1].icon : "", M.fare && M.st != M_LOOK && (M.st == M_RIDE || royal(M.fare - 1)) ? "   " : "", M.trips, M.gold);
    f32 s = sc * 1.4f, tw = icon_text_width(buf, s), y = sh * 0.12f;
    f32 bw = 110 * sc, w = MAX(tw, M.st == M_RIDE ? bw + 74 * sc : 0);
    r_quad2d((sw - w) * 0.5f - 5 * sc, y - 3 * sc, w + 10 * sc, 10 * s + (M.st == M_RIDE ? 20 : 6) * sc, 0, 0, 0, 0, 0, 0x70);
    icon_text_draw(buf, (sw - tw) * 0.5f, y, s, 0xffffffff);
    if (M.st != M_RIDE) return;
    /* the time left: green = two gold extra, yellow = one, red = none; coins under the parts */
    f32 k = CLAMP(M.clock / M.limit, 0.0f, 1.0f), x = (sw - bw) * 0.5f, by = y + 10 * s + 2 * sc;
    int b = bonus();
    u32 col = b == 2 ? 0x4CB050ff : b == 1 ? 0xF2CD37ff : ((int)(M.clock * 4.0f) & 1) ? 0xff5040ff : 0xB02A20ff;
    r_quad2d(x - sc, by - sc, bw + 2 * sc, 9 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, by, bw * k, 7 * sc, 0, 0, 0, 0, 0, col);
    r_quad2d(x + bw * FAST2, by - sc, sc, 9 * sc, 0, 0, 0, 0, 0, 0xffffffff);
    r_quad2d(x + bw * FAST1, by - sc, sc, 9 * sc, 0, 0, 0, 0, 0, 0xffffffff);
    snprintf(buf, sizeof buf, "[CLOCK] %d", (int)ceilf(M.clock));
    icon_text_draw(buf, x + bw + 9 * sc, by - 1 * sc, sc, 0xffffffff);
    snprintf(buf, sizeof buf, "[GOLD] %d", pay_of() + b);
    icon_text_draw(buf, x - icon_text_width(buf, sc) - 9 * sc, by - 1 * sc, sc, 0xffffffff);
}
