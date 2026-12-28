/* The knights' army (see army.h) */
#include "army.h"
#include "giga.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "icons.h"
#include "atmos.h"
#include "shadow.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define ARMY_COLS 4
#define ARMY_GAP 3.4f /* between two in the ranks */
#define ARMY_OUT 45.0f /* they form up this far from the castle's middle (outside its walls) */

static struct {
    int on;          /* out marching (until all are dead) */
    double clock, next;
    Vec3 c;          /* the middle of the front rank */
    Vec3 dir;        /* the way they face (at him) */
    int alive[ARMY_N], hp[ARMY_N], slot[ARMY_N], kind[ARMY_N];
    Vec3 pos[ARMY_N]; /* where each one is while not a figure (and the last place while it was one) */
    int figs;        /* the figures are out (he is near) */
    int left;        /* how many still stand */
} R;

/* knight k's place in the ranks: ARMY_COLS across, rows behind the front */
static Vec3 rank_spot(int k) {
    Vec3 f = R.dir, s = v3(-f.z, 0, f.x);
    f32 col = (f32)(k % ARMY_COLS) - (ARMY_COLS - 1) * 0.5f, row = (f32)(k / ARMY_COLS);
    return v3_add(R.c, v3_add(v3_scale(s, col * ARMY_GAP), v3_scale(f, -row * ARMY_GAP)));
}

/* the castle: the middle of the knights' posts (group 11) up on the grass */
static int castle_spot(const World *w, Vec3 *out) {
    Vec3 s = v3(0, 0, 0);
    int n = 0;
    for (int i = 0; i < w->nposts; i++)
        if (w->posts[i].group == 11 && !world_dungeon(w, w->posts[i].pos)) s = v3_add(s, w->posts[i].pos), n++;
    if (!n) return 0;
    *out = v3_scale(s, 1.0f / (f32)n);
    return 1;
}

static void to_figures(Play *p) {
    for (int k = 0; k < ARMY_N; k++) {
        R.slot[k] = -1;
        if (!R.alive[k]) continue;
        Vec3 q = R.pos[k];
        q.y = play_ground_y(p->w, q) + 0.3f;
        R.slot[k] = peds_spawn_army(p->peds, q, atan2f(-R.dir.z, R.dir.x), R.hp[k], R.kind[k]);
    }
    R.figs = 1;
}

static void to_ghosts(Play *p) { /* he went far away: the figures go, their places and health are kept */
    for (int k = 0; k < ARMY_N; k++) {
        int s = R.slot[k];
        if (s >= 0 && p->peds->p[s].active && p->peds->p[s].army) {
            Ped *pd = &p->peds->p[s];
            R.pos[k] = pd->a.pos, R.hp[k] = MAX(1, pd->hp);
            pd->active = 0;
        }
        R.slot[k] = -1;
    }
    R.figs = 0;
}

void army_update(Play *p, f32 dt) {
    if (R.next <= 0) {
        const char *t = plat_getenv("BRW_ARMY"); /* test: the first one after this many seconds */
        R.next = t ? MAX(0.05, atof(t)) : ARMY_FIRST;
    }
    R.clock += dt;
    Vec3 me = p->me;
    if (!R.on) {
        if (R.clock < R.next) return;
        Vec3 c;
        if (!castle_spot(p->w, &c)) { R.next = R.clock + 60.0; return; }
        while (R.next <= R.clock) R.next += ARMY_EVERY; /* (19-12: the next on the hour clock) */
        R.on = 1, R.figs = 0, R.left = ARMY_N;
        R.dir = v3_norm(v3(me.x - c.x, 0, me.z - c.z));
        R.c = v3_add(c, v3_scale(R.dir, ARMY_OUT)); /* (out in front of the castle's walls, on his side) */
        if (plat_getenv("BRW_ARMY_NEAR")) { /* test (the boss sheet): this far in front of Redbeard, marching at him */
            f32 y = p->pl->hero.yaw, d = (f32)atof(plat_getenv("BRW_ARMY_NEAR"));
            R.c = v3_add(me, v3_scale(v3(cosf(y), 0, -sinf(y)), d > 0 ? d : 40.0f));
            R.dir = v3(-cosf(y), 0, sinf(y));
        }
        R.c.y = play_ground_y(p->w, R.c);
        for (int k = 0; k < ARMY_N; k++) {
            R.alive[k] = 1, R.hp[k] = k == ARMY_KING ? ARMY_KING_HP : ARMY_HP, R.slot[k] = -1, R.kind[k] = k == ARMY_KING ? -1 : (k * 7) % 5;
            R.pos[k] = rank_spot(k);
        }
        Combat *cb = p->cmb;
        snprintf(cb->msg, sizeof cb->msg, "[CASTLE][SWORD] THE KNIGHT ARMY IS COMING!");
        cb->msg_t = 5.0f;
        LOG("army: %d knights set off from %.0f %.0f after %.0f s of play (%.0f from him)", ARMY_N, c.x, c.z, R.clock, v3_dist_xz(c, me));
    }
    /* the ranks move at him (always: wherever he is) - the figures walk to their places, the others glide there */
    Vec3 to = v3(me.x - R.c.x, 0, me.z - R.c.z);
    f32 tl = sqrtf(to.x * to.x + to.z * to.z);
    if (tl > 1.0f) {
        Vec3 nd = v3_scale(to, 1.0f / tl);
        R.dir = v3_norm(v3_add(R.dir, v3_scale(v3_sub(nd, R.dir), CLAMP(dt * 0.6f, 0.0f, 1.0f)))); /* (they wheel round slowly) */
    }
    if (tl > 13.0f) R.c = v3_add(R.c, v3_scale(R.dir, ARMY_SPEED * dt));
    R.c.y = play_ground_y(p->w, R.c);
    int near = v3_dist_xz(R.c, me) < ARMY_NEAR && fabsf(R.c.y - me.y) < 60.0f;
    int far = v3_dist_xz(R.c, me) > ARMY_FAR || fabsf(R.c.y - me.y) > 90.0f;
    if (!R.figs && near) to_figures(p);
    else if (R.figs && far) to_ghosts(p);
    R.left = 0;
    for (int k = 0; k < ARMY_N; k++) {
        if (!R.alive[k]) continue;
        int s = R.slot[k];
        if (R.figs && s >= 0) {
            Ped *pd = &p->peds->p[s];
            if (!pd->active || !pd->army) { /* 19-12 (3: the whole army was gone after he died - 3DS): the slot went (he
                * came back far away and the far figures were tidied up, a slot taken for another): not fallen - a number again,
                * with its last place and health, a figure again when there is room */
                R.slot[k] = -1;
                if (TESTENV("BRW_LOGARMY")) LOG("army: knight %d lost his figure (kept)", k);
                R.left++;
                continue;
            }
            if (pd->hp <= 0 || pd->state == PED_DEAD) { /* fell */
                R.alive[k] = 0, R.slot[k] = -1;
                if (TESTENV("BRW_LOGARMY")) LOG("army: knight %d down", k);
                continue;
            }
            Vec3 spot = rank_spot(k);
            spot.y = play_ground_y(p->w, spot);
            if (!pd->hostile && v3_dist_xz(pd->a.pos, spot) > 18.0f && v3_dist_xz(spot, me) > 50.0f) /* held up by a wall / a house: on to his place */
                pd->a.pos = v3_add(spot, v3(0, 0.3f, 0)), pd->a.vel = v3(0, 0, 0);
            pd->goal = spot;
            pd->goal_yaw = atan2f(-R.dir.z, R.dir.x);
            if (TESTENV("BRW_LOGARMY") && !pd->hostile && !pd->pal && v3_dist_xz(pd->a.pos, me) < ARMY_FIGHT) LOG("army: knight %d - charge at %.0f from him, frame %u", k, v3_dist_xz(pd->a.pos, me), (unsigned)p->frame);
            pd->hostile = !pd->pal && (v3_dist_xz(pd->a.pos, me) < ARMY_FIGHT || pd->hostile); /* (once at him: they fight on) */
            R.pos[k] = pd->a.pos, R.hp[k] = MAX(1, pd->hp); /* (kept if the figure goes) */
        } else if (R.figs && s < 0) { /* (no slot was free when the others came out: try again) */
            Vec3 q = rank_spot(k);
            q.y = play_ground_y(p->w, q) + 0.3f;
            R.slot[k] = peds_spawn_army(p->peds, q, atan2f(-R.dir.z, R.dir.x), R.hp[k], R.kind[k]);
        } else {
            R.pos[k] = rank_spot(k);
        }
        R.left++;
    }
    static int lg;
    if (TESTENV("BRW_ARMYBLAST") && R.figs > 0 && p->frame % 300 == 0) { /* test: a bazooka blast in the middle of the ranks every 5 s */
        LOG("army test: blast, %d left", R.left);
        play_blast(p, R.c, 26.0f, 3.2f);
    }
    if (TESTENV("BRW_LOGARMY") && ++lg % 120 == 0)
        LOG("army: at %.0f %.0f, %.0f from him, %d left, figures %d", R.c.x, R.c.z, v3_dist_xz(R.c, me), R.left, R.figs);
    if (R.left == 0) { /* all down: the next one at its time on the hour clock */
        R.on = 0, R.figs = 0;
        Combat *cb = p->cmb;
        snprintf(cb->msg, sizeof cb->msg, "[SWORD][STAR] YOU DEFEATED THE KNIGHT ARMY!");
        cb->msg_t = 5.0f;
        p->sfx->hurra_t = 3.0f;
        LOG("army: beaten after %.0f s of play", R.clock);
    }
}

void army_hud(const Play *p, int sw, int sh, f32 sc) {
    if (!R.on || (!R.figs && !giga_active()) || v3_dist_xz(R.c, p->me) > giga_far(110.0f)) return;
    /* how many are left: a row of little shields under the top of the screen */
    f32 w = 7.0f * sc, x = (sw - ARMY_N * w) * 0.5f, y = 40.0f * sc;
    for (int k = 0; k < ARMY_N; k++)
        r_quad2d(x + k * w + sc, y, w - 2 * sc, 6.0f * sc, 0, 0, 0, 0, 0, !R.alive[k] ? 0x40404080 : k == ARMY_KING ? 0xF2CD37ff : 0xc81e1eff); /* (the king: gold) */
    icon_text_draw("[SWORD]", x - 14.0f * sc, y - 3.0f * sc, sc, 0xffffffff);
    (void)sh;
}


int army_song(Vec3 *at) {
    if (!R.on || R.left <= 0) return 0;
    *at = R.c;
    return 1;
}

void army_glow(const Play *p) {
    if (R.on && R.left > 0) { /* 19-12: a blue beam over the army, seen from far off - over the king while he stands,
                               * then over a knight still standing */
        int k = R.alive[ARMY_KING] ? ARMY_KING : -1;
        for (int j = 0; j < ARMY_N && k < 0; j++) if (R.alive[j]) k = j;
        if (k >= 0) {
            Vec3 at = R.pos[k];
            if (R.slot[k] >= 0 && p->peds->p[R.slot[k]].active && p->peds->p[R.slot[k]].army) at = p->peds->p[R.slot[k]].a.pos;
            shadow_beam_at(p, at, 3);
        }
    }
    if (!R.on || !R.figs || !R.alive[ARMY_KING] || R.slot[ARMY_KING] < 0) return;
    const Ped *pd = &p->peds->p[R.slot[ARMY_KING]];
    if (!pd->active || !pd->army || pd->hp <= 0) return;
    f32 pulse = 0.9f + 0.1f * sinf((f32)p->now * 2.6f);
    atmos_oglow(v3_add(pd->a.pos, v3(0, 3.2f, 0)), 6.5f * pulse, 0.85f, 220.0f); /* (the orange glow: gold round the king) */
}
