/* the Blacktron mutant: numbers far away / a figure near, his glow and HUD bar (see mutant.h) */
#include "mutant.h"
#include "shadow.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "../audio/audio.h"
#include "icons.h"
#include "atmos.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define MUT_NEAR BOSS_FIG     /* a figure within this of Redbeard */
#define MUT_FAR BOSS_FIG_FAR      /* none beyond this */
#define MUT_RESPAWN 600.0   /* beaten: a new one 10 minutes later */

static struct {
    int on, slot, hp, met;
    double clock, back;
    Vec3 home;
} M = {.slot = -1};

static f32 ground_y(const World *w, Vec3 p) {
    GroundHit g;
    if (world_ground(w, p.x, p.z, p.y + 6.0f, &g) && g.y > p.y - 12.0f) return g.y;
    return p.y;
}

static void to_numbers(Play *p) { /* (out of sight he walks home) */
    if (M.slot >= 0) {
        Ped *pd = &p->peds->p[M.slot];
        if (pd->active && pd->shadow == 4) M.hp = MAX(1, pd->hp), pd->active = 0;
    }
    M.slot = -1;
}

void mutant_update(Play *p, f32 dt) {
    const World *w = p->w;
    if (w->bt_c.y == 0) return; /* (no Blacktron base) */
    M.clock += dt;
    if (!M.on && M.back <= M.clock) {
        M.home = w->bt_gate;
        const char *spot = plat_getenv("BRW_MUTANT_AT"); /* test: "x,z" (his home there) */
        float sx, sz;
        if (spot && sscanf(spot, "%f,%f", &sx, &sz) == 2) M.home = v3(sx, p->me.y + 10.0f, sz);
        M.home.y = ground_y(w, v3_add(M.home, v3(0, 6.0f, 0)));
        M.on = 1, M.hp = MUTANT_HP, M.met = 0, M.slot = -1;
        LOG("mutant: at home by the Blacktron base %.0f %.1f %.0f", M.home.x, M.home.y, M.home.z);
    }
    if (!M.on) return;
    Peds *ps = p->peds;
    if (M.slot >= 0) {
        Ped *q = &ps->p[M.slot];
        if (q->active && q->shadow == 4 && q->hp > 0) M.hp = q->hp;
        else if (q->shadow == 4 && q->hp <= 0) { /* beaten */
            M.on = 0, M.slot = -1, M.back = M.clock + MUT_RESPAWN;
            Combat *c = p->cmb;
            snprintf(c->msg, sizeof c->msg, "[ALIEN][STAR] YOU DEFEATED THE MUTANT! [GOLD] 10");
            c->msg_t = 5.0f;
            p->sfx->hurra_t = 3.0f;
            LOG("mutant: beaten at %.0f %.0f after %.0f s of play", q->a.pos.x, q->a.pos.z, M.clock);
            return;
        } else M.slot = -1;
    }
    f32 d = v3_dist_xz(M.home, p->me), dy = fabsf(M.home.y - p->me.y);
    if (M.slot < 0) {
        if (d < MUT_NEAR && dy < 40.0f && p->me.y > 300.0f) {
            M.slot = peds_spawn_mutant(ps, M.home, 0.0f, M.hp, M.home);
            if (M.slot >= 0 && TESTENV("BRW_LOGMUTANT")) LOG("mutant: a figure at %.0f %.1f %.0f (slot %d, %.0f away)", M.home.x, M.home.y, M.home.z, M.slot, d);
        }
    } else {
        const Ped *q = &ps->p[M.slot];
        f32 dq = v3_dist_xz(q->a.pos, p->me);
        if (!M.met && dq < 34.0f) { /* the first time he comes for him: a warning */
            M.met = 1;
            Combat *c = p->cmb;
            snprintf(c->msg, sizeof c->msg, "[ALIEN][SKULL] THE BLACKTRON MUTANT! [FIST] WATCH OUT FOR HIS FIST!");
            c->msg_t = 5.0f;
            if (p->sfx->magic) snd_play(p->sfx->magic, 1.0f, 0.5f, 0, 0);
        }
        if (dq > MUT_FAR || fabsf(q->a.pos.y - p->me.y) > 60.0f) to_numbers(p);
    }
    static int lg;
    if (TESTENV("BRW_LOGMUTANT") && ++lg % 60 == 0 && M.slot >= 0) {
        const Ped *q = &ps->p[M.slot];
        LOG("mutant: at %.1f %.1f %.1f, %.1f from him, %.1f from home, hp %d", q->a.pos.x, q->a.pos.y, q->a.pos.z, v3_dist_xz(q->a.pos, p->me), v3_dist_xz(q->a.pos, M.home), q->hp);
    }
}

void mutant_glow(const Play *p) {
    if (!M.on || M.slot < 0) return;
    const Ped *pd = &p->peds->p[M.slot];
    if (!pd->active || pd->shadow != 4) return;
    f32 pulse = 0.85f + 0.15f * sinf((f32)p->now * 2.2f);
    atmos_gglow(v3_add(pd->a.pos, v3(0, 3.0f, 0)), 5.5f * pulse, 0.75f, 220.0f); /* the green glow round him */
    if (pd->reload_t > 0) atmos_gglow(actor_hand_s(&pd->a, 1), 1.2f, 1.0f, 150.0f); /* (the fist drawn back) */
}

void mutant_hud(const Play *p, int sw, int sh, f32 sc) {
    (void)sh;
    if (!M.on || M.slot < 0) return;
    const Ped *pd = &p->peds->p[M.slot];
    Vec3 d = v3_sub(pd->a.pos, p->me);
    if (d.x * d.x + d.z * d.z > 60.0f * 60.0f || fabsf(d.y) > 30.0f) return;
    f32 bw = MIN(sw * 0.4f, 200.0f * sc), bh = 6.0f * sc, x = (sw - bw) * 0.5f, y = 54.0f * sc;
    f32 k = CLAMP((f32)pd->hp / (f32)MUTANT_HP, 0.0f, 1.0f);
    icon_text_draw("[ALIEN]", x - 14.0f * sc, y - 2.0f * sc, sc, 0xffffffff);
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, 0x8CE03Aff);
}
