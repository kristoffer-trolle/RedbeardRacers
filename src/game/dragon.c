/* The dragon (round 39; racec2r0/prntdum: a green dragon carrying a brown basket on ropes, like a balloon).
 * It stands still east of the knights' castle and talks (very politely) when Redbeard is near. A sign in front sells it
 * (builds.c, BUILD_DRAGON, 8 gold); bought, it is a vehicle like the Octan helicopter (Parked.heli / PlayerState.heli
 * = 2, heli_fly): Redbeard stands in the basket, no engine - wing beats and now and then a roar; in the air the fire
 * button drops fire bombs (as strong as the bazooka). Parked on a heli pad it is saved like the helicopters.
 * Bought = owned for this game: lost somewhere (he died far away from it) it is back at its place. */
#include <stdio.h>
#include <string.h>

#include "dragon.h"
#include "kaiju.h"
#include "builds.h"
#include "carvis.h"
#include "speech.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"

#define DRG_S 0.3f       /* the model's scale as a vehicle (~22 high, the basket ~12 long) */
#define DRG_FEET 9.0f    /* Redbeard's feet above the basket's bottom (model units) */
#define BOMB_R 20.0f     /* a fire bomb: everything within this goes (the bazooka: 26) */
#define BOMB_COOL 0.9f

static struct {
    Model *m;
    Vec3 foot;  /* the basket's bottom (model units): middle of the lowest vertices */
    f32 talk_t, roar_t, flap_ph, cool;
    int nvo, ch_flap, was_flying;
    VoiceSet *vo;
    Sound *roar, *fart; /* (fart: the fire bombs - the player's meme sound, sfx/fart.bra via tools/tts/import_sfx.py) */
    const Sound *flap;
    Model *bomb_m;
    struct { Vec3 p, v; f32 t; } bomb[6];
} g_drg;

/* wing beats: two soft whooshes (low-passed noise swelling and fading) in a seamless loop */
static const Sound *flap_sound(Arena *a) {
    enum { PERIOD = 12000, N = PERIOD * 2 };
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    u32 r = 4242;
    f32 lp = 0, lp2 = 0;
    for (int i = 0; i < N; i++) {
        f32 t = (f32)(i % PERIOD) / PERIOD, env = t < 0.35f ? sinf(t / 0.35f * 3.14159265f) : 0.0f;
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f;
        lp += (nz - lp) * 0.05f;
        lp2 += (lp - lp2) * 0.15f;
        f32 v = 3.2f * lp2 * env + 0.25f * sinf(6.2831853f * 70.0f * (f32)i / 22050.0f) * env;
        d[i] = (s16)CLAMP(v * 20000.0f, -32000.0f, 32000.0f);
    }
    s->data = d;
    s->n = N;
    s->rate = 22050;
    return s;
}

void dragon_init(Arena *a, const char *root) {
    memset(&g_drg, 0, sizeof g_drg);
    g_drg.ch_flap = -1;
    const Model *b0 = model_load(a, root, "gamedata/racec2r0/prntdum.brm");
    if (b0) { /* our copy without the flat witch picture in the basket (Redbeard stands there) */
        Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
        BrmPart *pt = (BrmPart *)arena_alloc(a, sizeof(BrmPart) * b0->h->nparts, 4);
        if (m && pt) {
            *m = *b0;
            memcpy(pt, b0->parts, sizeof(BrmPart) * b0->h->nparts);
            for (int i = 0; i < b0->h->nparts; i++)
                if (pt[i].mat < b0->h->nmats && strstr(b0->mats[pt[i].mat].tex, "ktwtch")) pt[i].count = 0;
            m->parts = pt;
            m->gpu = NULL;
            r_model_upload(m, a);
            g_drg.m = m;
        } else {
            g_drg.m = (Model *)b0;
        }
        const BrmHeader *h = b0->h;
        f32 ps = 1.0f / (f32)(1 << h->pos_frac), cut = h->bmin[1] + (h->bmax[1] - h->bmin[1]) * 0.12f;
        f32 x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
        for (u32 i = 0; i < h->nverts; i++) {
            const BrmVert *v = &b0->verts[i];
            if (v->pos[1] * ps > cut) continue;
            x0 = MIN(x0, v->pos[0] * ps); x1 = MAX(x1, v->pos[0] * ps);
            z0 = MIN(z0, v->pos[2] * ps); z1 = MAX(z1, v->pos[2] * ps);
        }
        if (x0 > x1) x0 = x1 = z0 = z1 = 0;
        g_drg.foot = v3((x0 + x1) * 0.5f, h->bmin[1], (z0 + z1) * 0.5f);
    }
    g_drg.vo = vb_set("voices_tts/drg_n%d.bra", 8); /* (streamed: voicebank.h) */
    g_drg.nvo = vb_count(g_drg.vo);
    g_drg.roar = snd_load(a, root, "gamedata/racec2r0/dragon.bra");
    g_drg.fart = snd_load(a, root, "sfx/fart.bra");
    g_drg.flap = flap_sound(a);
    MeshBuilder mb;
    if (mb_begin(&mb, a, 2.0f)) { /* a fire bomb: a black ball with a burning top */
        mb_box(&mb, v3(-0.8f, -0.8f, -0.8f), v3(0.8f, 0.8f, 0.8f), 0x1b1b1b);
        mb_box(&mb, v3(-0.5f, 0.8f, -0.5f), v3(0.5f, 1.5f, 0.5f), 0xFE8A18);
        mb_box(&mb, v3(-0.25f, 1.5f, -0.25f), v3(0.25f, 1.9f, 0.25f), 0xF2CD37);
        g_drg.bomb_m = mb_finish(&mb, "fire bomb");
    }
}

/* model -> the vehicle's own space (x ahead, y up, z side): the basket's bottom at the origin, the nose ahead (model +z:
 * the head, arms and ears are all on that side) */
static Mat4 local_xf(void) {
    const f32 s = DRG_S;
    Vec3 f = g_drg.foot;
    Mat4 L = {{0, 0, -s, 0, 0, s, 0, 0, s, 0, 0, 0, -s * f.z, -s * f.y, s * f.x, 1}};
    return L;
}

void dragon_draw_vehicle(const Mat4 *cm) {
    if (!g_drg.m) return;
    Mat4 L = local_xf(), m = m4_mul(cm, &L);
    r_draw_model(g_drg.m, &m);
}

Vec3 dragon_seat(const Mat4 *cm) {
    f32 h = DRG_FEET * DRG_S;
    return v3(cm->m[12] + cm->m[4] * h, cm->m[13] + cm->m[5] * h, cm->m[14] + cm->m[6] * h);
}

const Sound *dragon_fart(void) { return g_drg.fart; }

int dragon_owned(const PlayerState *pl) {
    if (pl->in_car && pl->heli == 2) return 1;
    for (int i = 0; i < pl->nparked; i++)
        if (pl->parked[i].heli == 2) return 1;
    return 0;
}

void dragon_update(Play *p, int fire, f32 dt) {
    World *w = p->w;
    PlayerState *pl = p->pl;
    Sfx *sx = p->sfx;
    if (!g_drg.m || w->dragon_home.y == 0) return;
    int k = builds_find(w, BUILD_DRAGON), own = dragon_owned(pl);
    if (k >= 0) {
        if (own && !w->builds[k].bought) builds_set(w, k, 1); /* (one from the save file, on a heli pad) */
        else if (!own && w->builds[k].bought && pl->nparked < MAX_PARKED) { /* just bought - or lost: at its place, his */
            int vis = carvis_find("cr");
            pl->parked[pl->nparked++] = (Parked){vis < 0 ? 0 : vis, w->dragon_home, w->dragon_yaw, 2, 0, 0, 0, 0, {0}, 0};
            own = 1;
        }
    }
    int riding = pl->in_car && pl->heli == 2, flying = riding && !pl->car.on_ground;
    Vec3 me = p->me;
    if (!own) { /* for sale: small talk */
        f32 dme = v3_len(v3_sub(w->dragon_home, me));
        g_drg.talk_t -= dt;
        if (g_drg.talk_t <= 0 && dme < 70.0f) {
            g_drg.talk_t = play_rnd(16.0f, 24.0f);
            if (g_drg.nvo && speech_free(sx))
                speech_say(sx, vb_pick(g_drg.vo, (u32)(p->now * 7.0)), 2.8f * (1.0f - dme / 90.0f), 0.92f, 0, -1, 0);
        }
    }
    /* sounds: wing beats while he flies it (faster with speed), a roar on take-off and now and then */
    if (riding && g_drg.flap) {
        f32 sp = fabsf(pl->car.speed), up = flying ? 1.0f : 0.25f;
        f32 pitch = 0.8f + sp / 62.0f * 0.35f + (flying ? 0.1f : 0.0f);
        if (g_drg.ch_flap < 0 || !snd_playing(g_drg.ch_flap)) g_drg.ch_flap = snd_play(g_drg.flap, 0.3f, pitch, 0, 1);
        snd_set(g_drg.ch_flap, (0.18f + sp / 62.0f * 0.12f) * up + 0.05f, pitch, 0);
        g_drg.roar_t -= dt;
        if (g_drg.roar && ((flying && !g_drg.was_flying) || (flying && g_drg.roar_t <= 0))) {
            snd_play(g_drg.roar, 0.7f, play_rnd(0.85f, 1.05f), 0, 0);
            g_drg.roar_t = play_rnd(9.0f, 16.0f);
        }
    } else if (g_drg.ch_flap >= 0) {
        snd_stop(g_drg.ch_flap);
        g_drg.ch_flap = -1;
    }
    g_drg.was_flying = flying;
    /* fire bombs: only from the air, dropped from under the basket */
    g_drg.cool -= dt;
    if (fire && flying && g_drg.cool <= 0) {
        for (int q = 0; q < 6; q++) {
            if (g_drg.bomb[q].t > 0) continue;
            Mat4 cm = car_matrix(&pl->car);
            Vec3 f = car_forward(&pl->car);
            g_drg.bomb[q].p = v3(cm.m[12] - cm.m[4] * 1.5f, cm.m[13] - cm.m[5] * 1.5f, cm.m[14] - cm.m[6] * 1.5f);
            g_drg.bomb[q].v = v3(f.x * pl->car.speed * 0.7f, -4.0f + pl->car.vy * 0.5f, f.z * pl->car.speed * 0.7f);
            g_drg.bomb[q].t = 8.0f;
            g_drg.cool = BOMB_COOL;
            if (g_drg.fart) snd_play(g_drg.fart, 1.6f, play_rnd(0.9f, 1.1f), 0, 0);
            else if (sx->swish) snd_play(sx->swish, 0.8f, 0.6f, 0, 0);
            break;
        }
    }
    for (int q = 0; q < 6; q++) {
        if (g_drg.bomb[q].t <= 0) continue;
        g_drg.bomb[q].t -= dt;
        g_drg.bomb[q].v.y -= 30.0f * dt;
        Vec3 old = g_drg.bomb[q].p, np = v3_add(old, v3_scale(g_drg.bomb[q].v, dt));
        GroundHit g;
        int boom = g_drg.bomb[q].t <= 0 || world_raycast(w, old, np) < 1.0f;
        if (world_ground(w, np.x, np.z, old.y + 1.0f, &g) && np.y < g.y + 0.5f) boom = 1, np.y = g.y + 0.5f;
        if (np.y < w->sea_level || kaiju_inside(np, 1.0f)) boom = 1;
        for (int i = 0; i < p->traffic->n && !boom; i++)
            if (p->traffic->cars[i].active && v3_len(v3_sub(p->traffic->cars[i].pos, np)) < 4.0f) boom = 1;
        g_drg.bomb[q].p = np;
        if (boom) {
            g_drg.bomb[q].t = 0;
            play_blast(p, np, BOMB_R, 2.0f);
            if (TESTENV("BRW_DRAGON")) LOG("dragon bomb at %.0f %.1f %.0f", np.x, np.y, np.z);
        }
    }
}

void dragon_draw(const Play *p) {
    const World *w = p->w;
    if (!g_drg.m || w->dragon_home.y == 0) return;
    if (!dragon_owned(p->pl)) { /* for sale: standing at its place */
        Vec3 d = v3_sub(w->dragon_home, p->eye);
        if (v3_dot(d, d) < 500.0f * 500.0f) {
            Mat4 cm = yaw_matrix(w->dragon_home, w->dragon_yaw);
            dragon_draw_vehicle(&cm);
        }
    }
    for (int q = 0; q < 6 && g_drg.bomb_m; q++) {
        if (g_drg.bomb[q].t <= 0) continue;
        Mat4 m = m4_translate(g_drg.bomb[q].p);
        r_draw_model(g_drg.bomb_m, &m);
    }
}
