/* 19-12: the dungeon's game side (see dungeon.h) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "dungeon.h"
#include "safe.h"
#include "atmos.h"
#include "icons.h"
#include "portal.h"
#include "trophies.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "../platform/platform.h"
#include "lang.h"

#define MAX_MOB 10
#define MAX_LAVA 7
#define MAX_SPIKE 5
#define SPIKE_K 2.0f            /* 20-12: the spike traps twice as big (plate, spikes, where they hit) */
#define SPIKE_S (1.2f * SPIKE_K) /* the plate's half width */
#define MAX_DART 4
#define MAX_BEAM 2
#define BEAM_R 1.4f /* half width (as the volcano tunnel's lava falls, volcano.c) */
#define BEAM_H 20.0f /* floor to ceiling */
#define FADE_OUT 0.3f
#define FADE_IN 0.45f

enum { W_OUT, W_HALL, W_ROOM };
enum { ACT_NONE, ACT_HALL, ACT_UP, ACT_WAVE1, ACT_NEXT, ACT_EXIT, ACT_DIED, ACT_RETRY };

static struct {
    int where, wave, act;
    int ask, ask_wave, ask_sel; /* knocked out in a wave: the menu is open, which wave, the line marked */
    f32 fade; int fading; /* fading: 1 out (to black), 2 in */
    int mob[MAX_MOB], nmob, boss;
    int chest; /* 0 none, 1 there, 2 opened */
    int safe;  /* 22-12 (now and then - rarely): this wave's reward is a money safe ({X} and a sum), not the chest */
    Vec3 chest_p;
    f32 chest_t;
    int reward, coins, crown; f32 coin_t, reward_t, banner_t;
    int portal;
    u8 ob_on[DG_OBS];
    struct { Vec3 p; f32 hx, hz; } lava[MAX_LAVA];
    int nlava;
    struct { Vec3 p; f32 ph; } spike[MAX_SPIKE];
    int nspike;
    struct { Vec3 p; f32 v; int on; } dart[MAX_DART];
    f32 dart_t, dart_every;
    struct { Vec3 c; f32 amp, per, ph; } beam[MAX_BEAM]; /* 19-12: lava falling from the ceiling, sweeping along x */
    int nbeam; f32 beam_t;
    f32 hurt_cd;
    int jt; f32 jt_t;
    int helper, helper_waves; /* 19-12: Johnny Thunder paid to come along (his ped slot, -1: no), how many waves he has been in */
    u32 rng;
    Model *lava_m[2], *plate_m, *spikes_m, *dart_m, *beam_m;
    Sound *fanfare, *jt_say;
} D;

static u32 rnd_(void) { D.rng = D.rng * 1664525u + 1013904223u; return D.rng >> 8; }
static f32 frnd_(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)(rnd_() & 0xffff) / 65535.0f; }

/* "ta-da-da-DAA": a rising brass-like arpeggio (synthesized: no file) */
static Sound *make_fanfare(Arena *a) {
    const int n = 22050 * 13 / 10;
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, (size_t)n * sizeof(s16), 32);
    if (!s || !d) return NULL;
    static const f32 note[4] = {523.25f, 659.25f, 783.99f, 1046.5f}, at[4] = {0.0f, 0.12f, 0.24f, 0.40f};
    f32 ph[4] = {0, 0, 0, 0};
    for (int i = 0; i < n; i++) {
        f32 t = (f32)i / 22050.0f, v = 0;
        for (int k = 0; k < 4; k++) {
            f32 tt = t - at[k];
            if (tt < 0) continue;
            f32 len = k == 3 ? 0.9f : 0.16f;
            f32 env = MIN(1.0f, tt / 0.01f) * (tt < len ? 1.0f : expf(-(tt - len) / 0.05f)) * (k == 3 ? expf(-tt / 0.8f) : 1.0f);
            ph[k] += note[k] / 22050.0f;
            f32 x = ph[k] - floorf(ph[k]);
            v += env * (0.55f * sinf(6.2831853f * x) + 0.3f * (x < 0.5f ? 1.0f : -1.0f) * 0.5f + 0.15f * sinf(12.566371f * x));
        }
        d[i] = (s16)CLAMP(v * 9000.0f, -32000.0f, 32000.0f);
    }
    s->data = d, s->n = (u32)n, s->rate = 22050;
    return s;
}

void dungeon_init(Arena *a, const char *root) {
    D.helper = -1;
    D.rng = 4242u;
    D.jt = D.boss = -1;
    MeshBuilder mb;
    for (int k = 0; k < 2; k++) { /* lava: a 1x1 pit (scaled), bubbly orange / yellow / red patches, a black rim; two looks swapped (it boils) */
        if (!mb_begin(&mb, a, 2.0f)) break;
        mb_box(&mb, v3(-0.5f, -0.02f, -0.5f), v3(0.5f, 0.03f, 0.5f), 0x2a0a04);
        u32 r = 77u + (u32)k * 31u;
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 5; j++) {
                r = r * 1664525u + 1013904223u;
                static const u32 col[4] = {0xff5a10, 0xff8a1a, 0xffc830, 0xe02a08};
                f32 x0 = -0.45f + i * 0.18f, z0 = -0.45f + j * 0.18f;
                mb_box(&mb, v3(x0, 0.03f, z0), v3(x0 + 0.18f, 0.05f + (f32)((r >> 12) & 3) * 0.004f, z0 + 0.18f), col[(r >> 20) & 3]);
            }
        D.lava_m[k] = mb_finish(&mb, "dungeon lava");
    }
    if (mb_begin(&mb, a, 3.0f)) { /* the spike plate: dark bronze with holes */
        mb_box(&mb, v3(-1, -0.02f, -1), v3(1, 0.08f, 1), 0x5a4a2a);
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) mb_box(&mb, v3(-0.8f + i * 0.45f, 0.08f, -0.8f + j * 0.45f), v3(-0.6f + i * 0.45f, 0.1f, -0.6f + j * 0.45f), 0x140c04);
        D.plate_m = mb_finish(&mb, "dungeon plate");
    }
    if (mb_begin(&mb, a, 3.0f)) { /* the spikes (pushed up out of the plate) */
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                f32 x = -0.7f + i * 0.45f, z = -0.7f + j * 0.45f;
                mb_box(&mb, v3(x - 0.07f, 0, z - 0.07f), v3(x + 0.07f, 1.0f, z + 0.07f), 0xb8b8c0);
                mb_box(&mb, v3(x - 0.035f, 1.0f, z - 0.035f), v3(x + 0.035f, 1.3f, z + 0.035f), 0xe8e8f0);
            }
        D.spikes_m = mb_finish(&mb, "dungeon spikes");
    }
    if (mb_begin(&mb, a, 2.0f)) { /* a dart: along +x */
        mb_box(&mb, v3(-0.8f, -0.05f, -0.05f), v3(0.6f, 0.05f, 0.05f), 0x6a4a22);
        mb_box(&mb, v3(0.6f, -0.09f, -0.09f), v3(0.9f, 0.09f, 0.09f), 0x404040);
        mb_box(&mb, v3(-0.9f, -0.18f, -0.02f), v3(-0.6f, 0.18f, 0.02f), 0xd02020);
        D.dart_m = mb_finish(&mb, "dungeon dart");
    }
    if (mb_begin(&mb, a, 4.0f)) { /* the lava fall: a thin glowing column 1 high (scaled to the ceiling) and its splash */
        mb_box(&mb, v3(-BEAM_R, 0, -BEAM_R), v3(BEAM_R, 1.0f, BEAM_R), 0xffa030);
        mb_box(&mb, v3(-3.2f, 0, -3.2f), v3(3.2f, 0.012f, 3.2f), 0xff6010);
        D.beam_m = mb_finish(&mb, "dungeon lava fall");
    }
    D.fanfare = make_fanfare(a);
    D.jt_say = snd_load(a, root, "sfx/voice_jt_careful.bra"); /* "Pas på derinde!" ("voice": quiet on the title screen) */
}


static int mobs_left(const Peds *ps) {
    int n = 0;
    for (int k = 0; k < D.nmob; k++) {
        const Ped *pd = &ps->p[D.mob[k]];
        n += pd->active && pd->mob && pd->state != PED_DEAD && pd->hp > 0;
    }
    return n;
}

static void set_cover(World *w, int k, int on) {
    D.ob_on[k] = (u8)on;
    for (int t = 0; t < w->dg_ob_nt[k]; t++) w->tris[w->dg_ob_t0[k] + t].surf = on ? 1 : 3; /* (wall / go-through: worldgen S_WALL, S_GONE) */
}

/* a free spot on the floor (local x, z) - not on cover, not on another trap, not at the door, the portal, the chest */
static int free_spot(const World *w, f32 x, f32 z, f32 r) {
    const f32 R = w->dg_ar_r;
    if (fabsf(x) > R - 4.0f - r || fabsf(z) > R - 4.0f - r) return 0;
    if (x * x + z * z < (7.0f + r) * (7.0f + r)) return 0;              /* the chest */
    if (z < -R + 14.0f + r && fabsf(x) < 16.0f + r) return 0;           /* where he comes in, the exit */
    if (z > R - 12.0f - r && fabsf(x) < 10.0f + r) return 0;            /* the portal */
    Vec3 c = w->dg_ar_c;
    for (int k = 0; k < w->dg_nob; k++)
        if (D.ob_on[k] && x + c.x > w->dg_ob_min[k].x - r - 1.0f && x + c.x < w->dg_ob_max[k].x + r + 1.0f &&
            z + c.z > w->dg_ob_min[k].z - r - 1.0f && z + c.z < w->dg_ob_max[k].z + r + 1.0f) return 0;
    for (int k = 0; k < D.nlava; k++)
        if (fabsf(x + c.x - D.lava[k].p.x) < D.lava[k].hx + r + 1.5f && fabsf(z + c.z - D.lava[k].p.z) < D.lava[k].hz + r + 1.5f) return 0;
    for (int k = 0; k < D.nspike; k++)
        if (fabsf(x + c.x - D.spike[k].p.x) < SPIKE_S + r + 1.5f && fabsf(z + c.z - D.spike[k].p.z) < SPIKE_S + r + 1.5f) return 0;
    return 1;
}

/* 19-12 (the next room was full of the last one's dead and slime): the dead, the corpses, the slime puddles and
 * blobs, the ones turned into pirates and the fires - all gone (also as he leaves) */
static void clear_room(Play *p) {
    World *w = p->w;
    Vec3 c = v3(w->dg_ar_c.x, w->dg_ar_y, w->dg_ar_c.z);
    f32 r = w->dg_ar_r * 1.5f + 10.0f;
    int nd = peds_clear_dead_near(p->peds, c, r), nc = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped *pd = &p->peds->p[i];
        Vec3 d = v3_sub(pd->a.pos, c);
        if (pd->active && pd->convert && v3_dot(d, d) < r * r) pd->active = 0, nc++;
    }
    if (nd || nc) LOG("dungeon: room cleared - %d dead, %d turned pirates", nd, nc);
    Combat *cb = p->cmb;
    for (int k = 0; k < 4; k++) cb->blob[k].t = 0;
    for (int k = 0; k < 8; k++) cb->slime[k].t = 0;
    for (int k = 0; k < 6; k++) cb->molo[k].t = 0, cb->mfire[k].t = 0;
}

static void build_wave(Play *p) {
    World *w = p->w;
    const int n = D.wave;
    const f32 R = w->dg_ar_r, fy = w->dg_ar_y;
    const Vec3 c = w->dg_ar_c;
    peds_clear_mobs(p->peds);
    clear_room(p);
    D.rng = 9176u + (u32)n * 7919u + (u32)(p->now * 1000.0);
    int boss = n % 5 == 0, mini = !boss && n % 3 == 0;
    /* the cover: about half the pieces, at least 3 */
    int on = 0;
    for (int k = 0; k < w->dg_nob; k++) { int o = (rnd_() % 100) < 45; set_cover(w, k, o); on += o; }
    while (on < 3 && w->dg_nob) { int k = (int)(rnd_() % (u32)w->dg_nob); if (!D.ob_on[k]) set_cover(w, k, 1), on++; }
    /* traps */
    D.nlava = D.nspike = 0;
    int nl = boss ? 3 : MIN(n - 1, MAX_LAVA), ns = n >= 3 ? MIN((n - 1) / 2, MAX_SPIKE) : 0;
    for (int t = 0; t < 200 && D.nlava < nl; t++) {
        f32 hx = frnd_(2.2f, 4.5f), hz = frnd_(2.2f, 4.5f), x = frnd_(-R, R), z = frnd_(-R, R);
        if (!free_spot(w, x, z, MAX(hx, hz))) continue;
        D.lava[D.nlava].p = v3(c.x + x, fy, c.z + z), D.lava[D.nlava].hx = hx, D.lava[D.nlava].hz = hz, D.nlava++;
    }
    for (int t = 0; t < 200 && D.nspike < ns; t++) {
        f32 x = frnd_(-R, R), z = frnd_(-R, R);
        if (!free_spot(w, x, z, SPIKE_S)) continue;
        D.spike[D.nspike].p = v3(c.x + x, fy, c.z + z), D.spike[D.nspike].ph = frnd_(0, 3.0f), D.nspike++;
    }
    D.dart_every = n >= 4 ? MAX(1.3f, 3.2f - 0.15f * (f32)n) : 0.0f;
    D.dart_t = 3.0f;
    for (int k = 0; k < MAX_DART; k++) D.dart[k].on = 0;
    /* the enemies: in the far half, facing him */
    D.nmob = 0, D.boss = -1;
    int nm = boss ? 1 : MIN(2 + (n - 1) * 2 / 3, MAX_MOB);
    int hp = 1 + (n - 1) / 2; /* 19-12 (wave 1 felt like they took no damage, and he died every time): waves 1-2 one hit, 3-4 two ... */
    f32 dmg = MIN(2.0f, 0.3f + 0.07f * (f32)n); /* (wave 1: a blow takes ~1/6 of his health - was ~1/3) */
    for (int i = 0, t = 0; i < nm && t < 300; t++) {
        f32 x = frnd_(-R + 6.0f, R - 6.0f), z = boss ? 12.0f : frnd_(4.0f, R - 8.0f);
        if (boss) x = 0;
        else if (!free_spot(w, x, z, 1.0f)) continue;
        int kind = (int)(rnd_() % 4u), ranged = kind == 1 || kind == 2;
        int armed = ranged ? 1 : 3;
        if (ranged && n >= 9 && rnd_() % 3 == 0) armed = 4;  /* a laser gun later on */
        if (!ranged && n >= 7 && rnd_() % 3 == 0) armed = 6; /* a chainsaw later on */
        int big = boss || (mini && i == 0);
        int h = boss ? 6 + 2 * n : mini && i == 0 ? (hp + 1) * 5 : hp; /* (19-12: boss wave 5 = 16 punches; mini boss (much
                                                                         * more health, but slower and hits harder): wave 3 = 15, 6 = 20, 9 = 30) */
        if (mini && i == 0 && n == 3) h = (h * 65 + 50) / 100; /* 20-12: the first mini boss (wave 3) had far too much - 65 %: 15 -> 10 */
        int s = peds_spawn_mob(p->peds, kind, v3(c.x + x, fy + 0.3f, c.z + z), 1.5707963f, h, armed, big, boss ? dmg * 1.6f : big ? dmg * 2.2f : dmg);
        if (s < 0) break;
        if (big && !boss) p->peds->p[s].a.speed_mul = 0.6f; /* (the mini boss: 40 % slower) */
        if (big) p->peds->p[s].a.tint = 0; /* (the glow is drawn: dungeon_draw) */
        if (big) D.boss = s;
        D.mob[D.nmob++] = s;
        i++;
    }
    /* 19-12: from wave 2, now and then a lava fall (or two) from the ceiling sweeping from side to side - never
     * near the door he comes in by (z > -R + 22) */
    D.nbeam = 0, D.beam_t = 0;
    if ((n >= 2 && rnd_() % 100 < (u32)MIN(30 + 5 * n, 65)) || TESTENV("BRW_DUNGEON_BEAM")) { /* (test: always) */
        int nb = n >= 6 && rnd_() % 2 ? 2 : 1;
        for (int b = 0; b < nb; b++) {
            f32 z = nb == 1 ? frnd_(-R + 24.0f, R - 14.0f) : (b == 0 ? frnd_(-R + 24.0f, -2.0f) : frnd_(6.0f, R - 14.0f));
            D.beam[b].c = v3(c.x, fy, c.z + z);
            D.beam[b].amp = R - 5.0f;
            D.beam[b].per = MAX(9.0f, 16.0f - 0.4f * (f32)n); /* (seconds over and back: slow enough to dodge) */
            D.beam[b].ph = frnd_(0, 6.2831853f);
            D.nbeam++;
        }
    }
    /* 19-12: weapons lying in the room - better the further in: 1 (2 from wave 4, +1 in a boss wave), drawn from the
     * first `lim` of the list (it grows with the wave), the better half more likely */
    {
        static const struct { int wpn, ammo; } k_loot[] = {
            {WPN_BOW, 8}, {WPN_PISTOL, 4}, {WPN_KNIFE, 1},                 /* from wave 1 */
            {WPN_LASER, 12}, {WPN_MUSKET, 3}, {WPN_SAW, 1},               /* 3 */
            {WPN_FREEZE, 8}, {WPN_SLIME, 4}, {WPN_MINIGUN, 40},           /* 5 */
            {WPN_FLAME, 20}, {WPN_BAZOOKA, 4}};                           /* 8 */
        int lim = n >= 8 ? 11 : n >= 5 ? 9 : n >= 3 ? 6 : 3;
        int ng = 1 + (n >= 4) + boss, got = 0;
        for (int t = 0; t < 200 && got < ng; t++) {
            f32 x = frnd_(-R + 6.0f, R - 6.0f), z = frnd_(-R + 16.0f, R - 14.0f);
            if (!free_spot(w, x, z, 1.5f)) continue;
            int a = (int)(rnd_() % (u32)lim), b2 = (int)(rnd_() % (u32)lim), k = MAX(a, b2);
            combat_drop_weapon(p->cmb, v3(c.x + x, fy + 0.1f, c.z + z), k_loot[k].wpn, k_loot[k].ammo);
            LOG("dungeon: a weapon (%d, %d shots) at %.0f %.0f", k_loot[k].wpn, k_loot[k].ammo, x, z);
            got++;
        }
    }
    D.chest = 0, D.portal = 0, D.coins = 0, D.reward_t = 0;
    D.reward = (1 + n) * (boss ? 2 : 1) + (mini ? (1 + n) / 2 : 0); /* (19-12: less at first - wave 1 2 gold, 2 3, mini boss 3 6, boss 5 12) */
    D.chest_p = v3(c.x, fy, c.z);
    D.safe = n >= 2 && rnd_() % 5 == 0; /* (1 in 5 waves, never the first) */
    if (TESTENV("BRW_DUNGEON_SAFE")) D.safe = 1; /* (test) */
    D.banner_t = 1.6f; /* (19-12: 3 s hid the room too long) */
    LOG("dungeon: wave %d%s%s - %d enemies (hp %d, hits x%.2f), %d cover, %d lava, %d spikes, darts %s, %d lava falls, reward %d gold", n,
        boss ? " (BOSS)" : "", mini ? " (mini boss)" : "", D.nmob, hp, dmg, on, D.nlava, D.nspike, D.dart_every > 0 ? "on" : "off", D.nbeam, D.reward);
}

/* 19-12: Johnny Thunder helps for JT_PRICE gold - his weapon changes every wave (fists, sword, pistol ... up to the
 * minigun), hard to kill (JT_HP, back to full every wave). He comes along up again when he is still alive, as a soldier
 * like the others (hp at most JT_HP_UP, the last wave's weapon) - and down again with him, without paying once more. */
static const u8 k_jt_wpn[] = {0, 3, 1, 2, 9, 4, 11, 10, 8, 7, 5}; /* Ped.armed: fists, sword, pistol, bow, musket, laser, freeze, slime, flame, bazooka, minigun */
static Ped *helper(Play *p) {
    if (D.helper < 0) return NULL;
    Ped *pd = &p->peds->p[D.helper];
    if (!pd->active || pd->state == PED_DEAD || !pd->merc || !pd->dhelp) { D.helper = -1; return NULL; }
    return pd;
}
static void helper_by(Play *p, Vec3 at, int up) { /* he stays with him: in the hall, or up out of the pyramid */
    Ped *pd = helper(p);
    if (!pd) return;
    pd->a.pos = v3_add(at, v3(2.5f, 0.5f, 1.5f)), pd->a.vel = v3(0, 0, 0);
    if (up) {
        pd->hp = MIN(pd->hp, JT_HP_UP);
        if (!pd->armed) pd->armed = 1;
    }
    LOG("dungeon: Johnny Thunder comes along %s (hp %d, armed %d)", up ? "up" : "in the hall", (int)pd->hp, pd->armed);
}
static void helper_to(Play *p, Vec3 at) { /* along with him, a little behind, armed for this wave */
    Ped *pd = helper(p);
    if (!pd) return;
    pd->a.pos = v3_add(at, v3(2.5f, 0.5f, 2.0f)), pd->a.vel = v3(0, 0, 0);
    pd->armed = k_jt_wpn[MIN(D.helper_waves, (int)sizeof k_jt_wpn - 1)];
    pd->hp = JT_HP;
    D.helper_waves++;
    LOG("dungeon: Johnny Thunder along (wave %d with him, armed %d)", D.helper_waves, pd->armed);
}
int dungeon_jt_near(const Play *p) {
    if (D.where != W_HALL || D.jt < 0 || D.helper >= 0 || D.ask) return 0;
    Vec3 d = v3_sub(p->pl->hero.pos, p->w->dg_jt);
    return d.x * d.x + d.z * d.z < 8.0f * 8.0f && fabsf(d.y) < 4.0f;
}
int dungeon_jt_hire(Play *p) {
    if (!dungeon_jt_near(p)) return 0;
    Combat *c = p->cmb;
    if (c->gold < JT_PRICE) {
        c->msg_t = 2.5f;
        snprintf(c->msg, sizeof c->msg, T("[GOLD][X] YOU DON'T HAVE %d GOLD"), JT_PRICE);
        return 0;
    }
    Ped *pd = &p->peds->p[D.jt];
    if (!pd->active) return 0;
    c->gold -= JT_PRICE;
    pd->guide = 0, pd->nohurt = 0;
    pd->merc = 1, pd->hostile = 0, pd->dhelp = 1;
    pd->hp = JT_HP;
    pd->armed = 0;
    pd->pace = 0.6f;
    D.helper = D.jt, D.jt = -1, D.helper_waves = 0;
    c->msg_t = 3.0f;
    snprintf(c->msg, sizeof c->msg, "[OK][FIST] JOHNNY THUNDER IS HELPING YOU!");
    LOG("dungeon: Johnny Thunder hired (slot %d), gold left %d", D.helper, c->gold);
    return 1;
}


static void do_act(Play *p) {
    World *w = p->w;
    switch (D.act) {
    case ACT_HALL:
        D.where = W_HALL;
        play_move_hero(p, w->dg_hall_in, 3.14159265f); /* (looking west: the portal) */
        helper_by(p, w->dg_hall_in, 0);
        D.jt = helper(p) ? -1 : peds_spawn_guide(p->peds, "jt", w->dg_jt, 3.14159265f);
        D.jt_t = 1.2f;
        LOG("dungeon: down in the hall (Johnny Thunder: slot %d)", D.jt);
        break;
    case ACT_UP:
        D.where = W_OUT, D.jt = -1;
        peds_clear_mobs(p->peds);
        play_move_hero(p, w->dg_pyr_out, -1.5707963f); /* (facing the way out) */
        helper_by(p, w->dg_pyr_out, 1);
        LOG("dungeon: back up in the pyramid");
        break;
    case ACT_WAVE1:
    case ACT_NEXT:
    case ACT_RETRY:
        D.wave = D.act == ACT_WAVE1 ? 1 : D.act == ACT_RETRY ? D.ask_wave : D.wave + 1;
        D.ask = 0;
        if (TESTENV("BRW_DUNGEON_WAVE") && D.act == ACT_WAVE1) D.wave = atoi(TESTENV("BRW_DUNGEON_WAVE"));
        D.where = W_ROOM, D.jt = -1;
        build_wave(p);
        play_move_hero(p, w->dg_ar_in, -1.5707963f); /* (north: at them) */
        helper_to(p, w->dg_ar_in);
        break;
    case ACT_EXIT:
    case ACT_DIED:
        D.ask = 0;
        if (D.act == ACT_DIED && D.where == W_ROOM) D.ask = 1, D.ask_wave = D.wave, D.ask_sel = 0;
        if (D.act == ACT_DIED && D.where == W_HALL && D.jt >= 0) { /* (20-12: knocked out in the hall itself - Johnny Thunder is there already) */
            play_move_hero(p, w->dg_hall_in, 3.14159265f);
            LOG("dungeon: up again in the hall");
            break;
        }
        LOG("dungeon: %s after wave %d", D.act == ACT_EXIT ? "out through the exit" : "knocked out", D.wave);
        D.where = W_OUT, D.jt = -1, D.boss = -1;
        peds_clear_mobs(p->peds);
        clear_room(p);
        for (int k = 0; k < w->dg_nob; k++) set_cover(w, k, 0);
        D.nlava = D.nspike = D.nbeam = 0, D.chest = 0, D.portal = 0;
        if (D.act == ACT_DIED) { /* 20-12: knocked out down here - back on his feet in the hall by Johnny Thunder (the
                                  * ladder up is the way out), not up above the pyramid */
            D.where = W_HALL;
            play_move_hero(p, w->dg_hall_in, 3.14159265f);
            helper_by(p, w->dg_hall_in, 0);
            D.jt = helper(p) ? -1 : peds_spawn_guide(p->peds, "jt", w->dg_jt, 3.14159265f);
            D.jt_t = 1.2f;
            LOG("dungeon: up again in the hall (Johnny Thunder: slot %d)", D.jt);
            break;
        }
        play_move_hero(p, w->dg_pyr_sky, -1.5707963f);
        helper_by(p, w->dg_pyr_sky, 1);
        p->pl->cam_snap = 0; /* (the camera glides after him as he drops) */
        break;
    }
    D.act = ACT_NONE;
}

static void go(int act) {
    if (D.fading) return;
    D.act = act, D.fading = 1;
}

int dungeon_died(Play *p) {
    if (D.where == W_OUT) return 0;
    D.act = ACT_DIED;
    do_act(p);
    D.fading = 2, D.fade = 1.0f;
    return 1;
}

int dungeon_asking(void) { return D.ask; }
int dungeon_ask_input(int up, int down, int ok) {
    if (!D.ask || D.fading) return 0;
    if (up) D.ask_sel = (D.ask_sel + 2) % 3;
    if (down) D.ask_sel = (D.ask_sel + 1) % 3;
    if (!ok) return 0;
    int ch = D.ask_sel;
    LOG("dungeon: after wave %d - %s", D.ask_wave, ch == 0 ? "the same wave again" : ch == 1 ? "the hall" : "out of the pyramid");
    if (ch == 1) D.ask = 0;
    else go(ch == 0 ? ACT_RETRY : ACT_EXIT);
    return ch + 1;
}

static Vec3 beam_pos(int k) {
    return v3_add(D.beam[k].c, v3(D.beam[k].amp * sinf(D.beam_t * 6.2831853f / D.beam[k].per + D.beam[k].ph), 0, 0));
}

static void hurt(Play *p, f32 frac, f32 hop, const Sound *s) {
    if (D.hurt_cd > 0 || p->cmb->dead_t > 0) return;
    D.hurt_cd = 0.6f;
    combat_damage(p->cmb, frac * combat_max_hp(p->cmb));
    if (hop > 0) p->pl->hero.vel.y = hop, p->pl->hero.on_ground = 0;
    if (s) snd_play(s, 0.9f, 1.0f, 0, 0);
}

int dungeon_safe_at(Vec3 *at) { return *at = D.chest_p, D.where == W_ROOM && D.chest == 1 && D.safe; }
int dungeon_safe_near(const Play *p) {
    if (D.where != W_ROOM || D.chest != 1 || !D.safe || D.fading) return 0;
    Vec3 d = v3_sub(p->pl->hero.pos, D.chest_p);
    return d.x * d.x + d.z * d.z < 5.0f * 5.0f && fabsf(d.y) < 3.0f;
}
int dungeon_safe_open(Play *p) { /* its sum was right: the gold, the fanfare, the portal */
    if (D.chest != 1) return 0;
    D.chest = 2;
    p->cmb->gold += D.reward;
    D.coins = MIN(D.reward, 30), D.coin_t = 0.35f, D.reward_t = 2.5f;
    if (D.fanfare) snd_play(D.fanfare, 1.0f, 1.0f, 0, 0);
    D.portal = 1;
    D.crown = 0;
    if (D.safe) snprintf(p->cmb->msg, sizeof p->cmb->msg, T("[SAFE][GOLD] THE SAFE IS OPEN: +%d GOLD"), D.reward), p->cmb->msg_t = 3.0f;
    if (D.wave == 3 && !trophies_have(0)) trophies_give(p, 0, v3_add(D.chest_p, v3(0, 2.0f, 0))), D.crown = 1, D.reward_t = 6.0f, p->cmb->msg_t = 0; /* 19-12: the pharaoh's
                             * crown - once: it goes home to the treasure table; played again, wave 3 has only the gold */
    LOG(D.safe ? "dungeon: safe of wave %d - %d gold (now %d)" : "dungeon: chest of wave %d - %d gold (now %d)", D.wave, D.reward, p->cmb->gold);
    return D.reward;
}

void dungeon_update(Play *p, f32 dt) {
    World *w = p->w;
    if (!w->dg_on) return;
    Actor *h = &p->pl->hero;
    static int t_start = -1;
    if (t_start < 0) t_start = TESTENV("BRW_DUNGEON") ? atoi(TESTENV("BRW_DUNGEON")) : 0; /* test: 1 = start in the hall, 2 = in wave 1 */
    if (t_start && p->frame == 20) D.act = t_start == 1 ? ACT_HALL : ACT_WAVE1, do_act(p), t_start = 0;
    if (TESTENV("BRW_DUNGEON_AUTO") && D.where == W_ROOM && !D.fading) { /* test: every 100 frames - all down, to the chest, into the portal; the exit at 700 */
        int f = p->frame % 100;
        if (f == 10) for (int k = 0; k < D.nmob; k++) if (p->peds->p[D.mob[k]].active && p->peds->p[D.mob[k]].mob) peds_hurt(p->peds, D.mob[k], 999, v3(0, 0, 1), 5.0f);
        if (f == 60) h->pos = v3_add(D.chest_p, v3(0, 0.3f, -1.0f));
        if (f == 80 && D.portal) h->pos = v3_add(w->dg_ar_portal, v3(0, 0.3f, -1.0f));
        if (p->frame == 700) h->pos = v3_add(w->dg_ar_exit, v3(0, 0.3f, 0.5f));
    }
    if (TESTENV("BRW_DUNGEON_NEAR") && D.where == W_ROOM && !D.fading && D.boss >= 0 && p->frame % 60 == 0) /* test: in front of the big one */
        h->pos = v3_sub(p->peds->p[D.boss].a.pos, v3(0, -0.3f, 7.0f)), h->yaw = -1.5707963f;
    /* the fade: out, the move, in */
    if (D.fading == 1) {
        D.fade += dt / FADE_OUT;
        h->vel.x = h->vel.z = 0;
        if (D.fade >= 1.0f) { D.fade = 1.0f; do_act(p); D.fading = 2; }
    } else if (D.fading == 2) {
        D.fade -= dt / FADE_IN;
        if (D.fade <= 0) D.fade = 0, D.fading = 0;
    }
    D.hurt_cd -= dt, D.banner_t -= dt, D.reward_t -= dt;
    if (D.coins > 0 && (D.coin_t -= dt) <= 0) { /* the gold pouring in: a coin sound a time, higher and higher */
        D.coins--, D.coin_t = 0.07f;
        if (p->sfx->coin) snd_play(p->sfx->coin, 0.75f, 0.9f + 0.03f * (f32)(20 - MIN(D.coins, 20)), 0, 0);
    }
    if (TESTENV("BRW_LOGMOB") && p->frame % 30 == 0 && D.where == W_ROOM) { /* test: the enemies' health */
        char b[400]; int n = 0;
        for (int k = 0; k < D.nmob && n < 360; k++) { const Ped *m = &p->peds->p[D.mob[k]]; n += snprintf(b + n, sizeof b - (size_t)n, "%d:%s hp %d st %d d %.1f sl %.1f b %d dn %d | ", D.mob[k], m->active && m->mob ? "on" : "off", m->hp, m->state, v3_len(v3_sub(m->a.pos, h->pos)), m->slimed_t, m->burning, m->a.dance); }
        LOG("mobs (hero hp %.0f): %s", p->cmb->hp, b);
    }
    if (D.fading || !p->have_hero || p->pl->in_car) return;
    Vec3 me = h->pos;
    if (D.ask) { /* (the menu is open: he stands still) */
        const char *t = TESTENV("BRW_DUNGEON_ASK"); /* test: this line, a second after */
        static int wait;
        if (t && ++wait > 60) wait = 0, D.ask_sel = CLAMP(atoi(t), 0, 2), dungeon_ask_input(0, 0, 1);
        return;
    }
    if (D.where == W_OUT) {
        if (h->on_ladder == w->dg_lad_pyr + 1 && me.y < w->dg_pyr_y - 2.5f) go(ACT_HALL); /* down the pit */
        return;
    }
    if (D.where == W_HALL) {
        if (TESTENV("BRW_DUNGEON_JT") && D.jt >= 0 && D.helper < 0 && !D.fading) { /* test: by him, pay, through the portal */
            play_move_hero(p, v3_add(w->dg_jt, v3(3.0f, 0.5f, 0)), 3.14159265f);
            p->cmb->gold += JT_PRICE;
            if (dungeon_jt_hire(p)) go(ACT_WAVE1);
        }
        if (h->on_ladder == w->dg_lad_hall + 1 && me.y > w->dg_hall_y + 9.0f) { go(ACT_UP); return; }
        Vec3 d = v3_sub(me, w->dg_hall_portal);
        if (d.x * d.x + d.z * d.z < 3.2f * 3.2f && fabsf(d.y) < 4.0f) { go(ACT_WAVE1); return; }
        if (D.jt >= 0) { /* Johnny Thunder: "pas på derinde!" when he comes near (again every 15 s) */
            D.jt_t -= dt;
            Vec3 j = v3_sub(me, w->dg_jt);
            if (D.jt_t <= 0 && j.x * j.x + j.z * j.z < 14.0f * 14.0f) {
                D.jt_t = 15.0f;
                if (D.jt_say) snd_play(D.jt_say, 1.6f, 1.0f, 0, 0);
                p->cmb->msg_t = 3.0f;
                snprintf(p->cmb->msg, sizeof p->cmb->msg, "[WARN][SKULL] CAREFUL IN THERE! IT'S DANGEROUS!");
            }
        }
        return;
    }
    /* the wave room */
    Vec3 d = v3_sub(me, w->dg_ar_exit);
    if (d.x * d.x + d.z * d.z < 2.8f * 2.8f && fabsf(d.y) < 4.0f) { go(ACT_EXIT); return; }
    if (D.portal) {
        d = v3_sub(me, w->dg_ar_portal);
        if (d.x * d.x + d.z * d.z < 3.2f * 3.2f && fabsf(d.y) < 4.0f) { go(ACT_NEXT); return; }
    }
    if (D.chest == 0 && mobs_left(p->peds) == 0) { /* all down: the chest */
        D.chest = 1, D.chest_t = 0;
        if (p->sfx->swish) snd_play(p->sfx->swish, 1.0f, 0.6f, 0, 0);
        LOG("dungeon: wave %d cleared - the chest is there", D.wave);
    }
    if (D.chest == 1) { /* 22-12: a money safe - {X} and a sum (safe.c -> dungeon_safe_open) */
        D.chest_t += dt;
        if (TESTENV("BRW_DUNGEON_AUTO") && p->frame % 100 == 60 && dungeon_safe_near(p)) dungeon_safe_open(p); /* (test: right after the move to it - no sum) */
        d = v3_sub(me, D.chest_p);
        if (!D.safe && d.x * d.x + d.z * d.z < 2.8f * 2.8f && fabsf(d.y) < 3.0f) dungeon_safe_open(p); /* (the chest: walked over, as before) */
    }
    /* traps */
    int low = me.y < w->dg_ar_y + 1.0f;
    for (int k = 0; k < D.nlava && low; k++)
        if (fabsf(me.x - D.lava[k].p.x) < D.lava[k].hx * 0.9f && fabsf(me.z - D.lava[k].p.z) < D.lava[k].hz * 0.9f) {
            hurt(p, 0.12f, 15.0f, p->sfx->burn);
            break;
        }
    D.beam_t += dt;
    for (int k = 0; k < D.nbeam; k++) { /* the lava falls: burn and throw him up (as the volcano tunnel's) */
        Vec3 b = beam_pos(k);
        f32 dx = me.x - b.x, dz = me.z - b.z;
        if (dx * dx + dz * dz < (BEAM_R + 0.8f) * (BEAM_R + 0.8f) && me.y < b.y + BEAM_H) {
            if (D.hurt_cd <= 0 && p->cmb->dead_t <= 0) combat_explode_big(p->cmb, v3(me.x, me.y + 1.5f, me.z), 0.35f); /* (a little burst of fire) */
            hurt(p, 0.2f, 16.0f, p->sfx->burn);
            if (TESTENV("BRW_DUNGEON_AUTO")) LOG("dungeon: burnt by lava fall %d", k);
        }
    }
    for (int k = 0; k < D.nspike; k++) {
        D.spike[k].ph = fmodf(D.spike[k].ph + dt, 3.0f);
        if (low && D.spike[k].ph > 2.0f && D.spike[k].ph < 2.8f && fabsf(me.x - D.spike[k].p.x) < 1.1f * SPIKE_K && fabsf(me.z - D.spike[k].p.z) < 1.1f * SPIKE_K)
            hurt(p, 0.15f, 12.0f, p->sfx->punch);
    }
    if (D.dart_every > 0 && (D.dart_t -= dt) <= 0) { /* a dart out of a hole in the west or east wall, at his height */
        D.dart_t = D.dart_every * frnd_(0.7f, 1.3f);
        for (int k = 0; k < MAX_DART; k++)
            if (!D.dart[k].on) {
                int east = rnd_() & 1;
                f32 z = CLAMP(me.z + frnd_(-6.0f, 6.0f), w->dg_ar_c.z - w->dg_ar_r + 3.0f, w->dg_ar_c.z + w->dg_ar_r - 3.0f);
                D.dart[k].p = v3(w->dg_ar_c.x + (east ? 1.0f : -1.0f) * (w->dg_ar_r - 0.5f), w->dg_ar_y + 1.7f, z);
                D.dart[k].v = east ? -34.0f : 34.0f;
                D.dart[k].on = 1;
                if (p->sfx->swish) snd_play(p->sfx->swish, 0.6f, 1.8f, 0, 0);
                break;
            }
    }
    for (int k = 0; k < MAX_DART; k++) {
        if (!D.dart[k].on) continue;
        f32 ox = D.dart[k].p.x;
        D.dart[k].p.x += D.dart[k].v * dt;
        if (fabsf(D.dart[k].p.x - w->dg_ar_c.x) > w->dg_ar_r) { D.dart[k].on = 0; continue; }
        f32 lo = MIN(ox, D.dart[k].p.x) - 0.5f, hi = MAX(ox, D.dart[k].p.x) + 0.5f;
        if (me.x > lo && me.x < hi && fabsf(me.z - D.dart[k].p.z) < 0.9f && D.dart[k].p.y > me.y && D.dart[k].p.y < me.y + 3.2f) {
            D.dart[k].on = 0;
            hurt(p, 0.1f, 0, p->sfx->bullet_hit);
        }
        Vec3 a = v3(ox, D.dart[k].p.y, D.dart[k].p.z); /* (the cover stops it) */
        if (world_raycast(w, a, D.dart[k].p) < 0.999f) D.dart[k].on = 0;
    }
}

void dungeon_vis(World *w, Vec3 eye) {
    if (!w->dg_on) return;
    int in = world_dungeon(w, eye);
    for (int i = w->dg_i0; i < w->dg_i1 && i < w->ninst; i++) w->inst[i].hidden = !in;
    for (int k = 0; k < w->dg_nob; k++)
        if (w->dg_ob_inst[k] < w->ninst) w->inst[w->dg_ob_inst[k]].hidden = !in || !D.ob_on[k];
}

static u32 hue(f32 t) { /* a bright colour going round the rainbow */
    f32 r = 0.5f + 0.5f * sinf(t), g = 0.5f + 0.5f * sinf(t + 2.094f), b = 0.5f + 0.5f * sinf(t + 4.189f);
    return ((u32)(r * 255) << 16) | ((u32)(g * 255) << 8) | (u32)(b * 255);
}

void dungeon_draw(const Play *p) {
    const World *w = p->w;
    if (!w->dg_on || !world_dungeon(w, p->eye)) return;
    f32 t = (f32)p->now;
    if (D.where == W_HALL || world_dungeon(w, p->eye)) portal_swirl(w->dg_hall_portal, v3(1, 0, 0), 0.3f, p->now);
    if (D.where != W_ROOM) return;
    for (int k = 0; k < D.nlava; k++) {
        const Model *m = D.lava_m[((int)(t * 3.0f) + k) & 1];
        if (!m) continue;
        Vec3 c = D.lava[k].p;
        f32 sx = D.lava[k].hx * 2.0f, sz = D.lava[k].hz * 2.0f;
        Mat4 xf = {{sx, 0, 0, 0, 0, 1, 0, 0, 0, 0, sz, 0, c.x, c.y, c.z, 1}};
        r_draw_model(m, &xf);
        atmos_oglow(v3_add(c, v3(0, 0.6f, 0)), MAX(sx, sz) * 0.9f, 0.55f, 70.0f);
    }
    for (int k = 0; k < D.nspike; k++) {
        Vec3 c = D.spike[k].p;
        f32 ph = D.spike[k].ph, up = ph > 2.0f && ph < 2.8f ? 0.0f : ph > 1.6f && ph <= 2.0f ? -1.05f + 0.1f * sinf(t * 60.0f) : -1.3f;
        Mat4 pl = {{SPIKE_S, 0, 0, 0, 0, 1, 0, 0, 0, 0, SPIKE_S, 0, c.x, c.y, c.z, 1}};
        Mat4 sp = {{SPIKE_S, 0, 0, 0, 0, 1.4f * SPIKE_K, 0, 0, 0, 0, SPIKE_S, 0, c.x, c.y + up * 1.4f * SPIKE_K, c.z, 1}};
        if (D.spikes_m && up > -1.29f) r_draw_model(D.spikes_m, &sp);
        if (D.plate_m) r_draw_model(D.plate_m, &pl);
    }
    for (int k = 0; k < D.nbeam && D.beam_m; k++) {
        Vec3 c = beam_pos(k);
        f32 wob = 1.0f + 0.08f * sinf(t * 9.0f + (f32)k); /* (it ripples) */
        Mat4 m = {{wob, 0, 0, 0, 0, BEAM_H, 0, 0, 0, 0, wob, 0, c.x, c.y, c.z, 1}};
        r_draw_model(D.beam_m, &m);
        atmos_glow(v3_add(c, v3(0, 1.5f, 0)), 5.0f, 1.0f);
    }
    for (int k = 0; k < MAX_DART; k++)
        if (D.dart[k].on && D.dart_m) {
            Vec3 c = D.dart[k].p;
            f32 s = D.dart[k].v > 0 ? 1.0f : -1.0f;
            Mat4 xf = {{s, 0, 0, 0, 0, 1, 0, 0, 0, 0, s, 0, c.x, c.y, c.z, 1}};
            r_draw_model(D.dart_m, &xf);
        }
    if (D.chest == 1) { /* the safe rises out of the floor, and an arrow over it */
        f32 s = 0.95f * MIN(1.0f, D.chest_t * 2.0f), cs = s, sn = 0;
        Vec3 c = D.chest_p;
        if (D.safe) safe_draw(v3(c.x, c.y + 0.1f, c.z), 1.5707963f, s, 0); /* (its door to the room's door) */
        else if (combat_chest_model()) { /* the chest, turning */
            f32 cs2 = cosf(t * 1.2f) * s * 0.53f, sn2 = sinf(t * 1.2f) * s * 0.53f, s2 = s * 0.53f;
            Mat4 xf = {{cs2, 0, -sn2, 0, 0, s2, 0, 0, sn2, 0, cs2, 0, c.x, c.y + 0.1f, c.z, 1}};
            r_draw_model(combat_chest_model(), &xf);
        }
        if (D.wave == 3 && !trophies_have(0) && trophies_model(0)) { /* (the crown floats over the chest, turning) */
            Mat4 cx = {{cs * 2, 0, -sn * 2, 0, 0, s * 2, 0, 0, sn * 2, 0, cs * 2, 0, c.x, c.y + (D.safe ? 5.4f : 1.9f) + 0.25f * sinf(t * 2.2f), c.z, 1}};
            r_draw_model(trophies_model(0), &cx);
        }
        combat_marker(v3_add(c, v3(0, D.safe ? 1.2f : -1.6f, 0)), t);
        atmos_oglow(v3_add(c, v3(0, 1.5f, 0)), 5.0f, 0.5f, 80.0f);
    }
    if (D.portal) portal_swirl(w->dg_ar_portal, v3(0, 0, -1), 0.3f, p->now);
    atmos_glow_green(w->dg_exit_sign, 4.0f); /* (the exit sign lights up) */
    if (D.boss >= 0) { /* the big one glows in changing colours (the boss: the whole rainbow; a mini boss: gold) */
        Ped *pd = &p->peds->p[D.boss];
        if (pd->active && pd->mob && pd->state != PED_DEAD) {
            int boss = D.wave % 5 == 0;
            Vec3 gp = v3_add(pd->a.pos, v3(0, 4.0f, 0));
            if (boss) {
                pd->a.tint = hue(t * 2.0f);
                atmos_oglow(gp, 9.0f, 0.8f, 90.0f);
            } else { /* 19-12: mini bosses in different colours - gold, turquoise, red (by the wave: 3, 6, 9, 12 ...) */
                static const u32 tint[3] = {0, 0x60ffd0, 0xff5a4a}; /* (turquoise, not slime green) */
                int col = (D.wave / 3 - 1) % 3;
                f32 pulse = 0.45f + 0.15f * sinf(t * 4.0f);
                pd->a.tint = tint[col];
                if (col == 0) atmos_oglow(gp, 6.5f, pulse, 90.0f);
                else if (col == 1) atmos_gglow(gp, 6.5f, pulse, 90.0f);
                else atmos_rglow(gp, 6.5f, pulse, 90.0f);
            }
        }
    }
}

void dungeon_hud(const Play *p, int sw, int sh, f32 sc) {
    char buf[160];
    if (D.where == W_ROOM && D.fade < 0.99f) {
        int left = mobs_left(p->peds);
        snprintf(buf, sizeof buf, T("[PYRAMID] WAVE %d   [SKULL] %d"), D.wave, left);
        f32 s = sc * 1.6f, tw = icon_text_width(buf, s);
        r_quad2d((sw - tw) * 0.5f - 5 * sc, sh * 0.13f - 3 * sc, tw + 10 * sc, 10 * s + 6 * sc, 0, 0, 0, 0, 0, 0x60);
        icon_text_draw(buf, (sw - tw) * 0.5f, sh * 0.13f, s, 0xffffffffu);
        if (D.banner_t > 0) { /* "WAVE n" big at the start (a boss: in red) */
            int boss = D.wave % 5 == 0, mini = !boss && D.wave % 3 == 0;
            snprintf(buf, sizeof buf, boss ? T("[SKULL][SKULL][SKULL] WAVE %d") : mini ? T("[SKULL][SKULL] WAVE %d") : T("[PYRAMID] WAVE %d"), D.wave);
            f32 bs = sc * 2.2f, bw = icon_text_width(buf, bs); /* (19-12: smaller and higher up - not over the room in front of him) */
            if (bw > sw * 0.9f) bs *= sw * 0.9f / bw, bw = icon_text_width(buf, bs);
            u32 a8 = (u32)(255.0f * CLAMP(D.banner_t / 0.6f, 0.0f, 1.0f));
            icon_text_draw(buf, (sw - bw) * 0.5f, sh * 0.22f, bs, (boss ? 0xff404000u : 0xF2CD3700u) | a8);
        }
        if (D.reward_t > 0) { /* the reward: big, gold, pulsing */
            snprintf(buf, sizeof buf, T("[CHEST][GOLD] +%d GOLD!"), D.reward);
            f32 bs = sc * (2.8f + 0.2f * sinf((f32)p->now * 8.0f)), bw = icon_text_width(buf, bs);
            if (bw > sw * 0.9f) bs *= sw * 0.9f / bw, bw = icon_text_width(buf, bs);
            u32 a8 = (u32)(255.0f * CLAMP(D.reward_t, 0.0f, 1.0f));
            icon_text_draw(buf, (sw - bw) * 0.5f, sh * 0.38f, bs, 0xF2CD3700u | a8);
            if (D.crown) { /* 19-12: wave 3, the first time - the pharaoh's crown, going home to the treasure table */
                snprintf(buf, sizeof buf, "[STAR][OK] THE PHARAOH'S GOLDEN CROWN! [HEART][SWORD]");
                f32 cs2 = sc * 2.6f, cw = icon_text_width(buf, cs2);
                if (cw > sw * 0.9f) cs2 *= sw * 0.9f / cw, cw = icon_text_width(buf, cs2);
                icon_text_draw(buf, (sw - cw) * 0.5f, sh * 0.38f + sc * 4.6f * 8.0f, cs2, 0xFFF08000u | a8);
            }
        }
    }
    if (D.ask && !D.fading) { /* knocked out in a wave: where to go on? */
        char ln[3][160];
        snprintf(ln[0], sizeof ln[0], T("[SWORD] TRY WAVE %d AGAIN"), D.ask_wave);
        snprintf(ln[1], sizeof ln[1], "%s", lang_tr("[PIRATE] TO THE ENTRANCE"));
        snprintf(ln[2], sizeof ln[2], "%s", lang_tr("[BACK] OUT OF THE PYRAMID"));
        f32 s = sc * 1.5f, mw = 0, lh = 17.0f * sc * 1.2f;
        for (int k = 0; k < 3; k++) mw = MAX(mw, icon_text_width(ln[k], s));
        if (mw > sw * 0.86f) s *= sw * 0.86f / mw, mw = sw * 0.86f;
        f32 x = (sw - mw) * 0.5f, y = sh * 0.36f;
        r_quad2d(x - 12 * sc, y - 10 * sc, mw + 24 * sc, 3 * lh + 14 * sc, 0, 0, 0, 0, 0, 0xF2CD37a0);
        r_quad2d(x - 10 * sc, y - 8 * sc, mw + 20 * sc, 3 * lh + 10 * sc, 0, 0, 0, 0, 0, 0x101010e0);
        for (int k = 0; k < 3; k++) {
            if (k == D.ask_sel) r_quad2d(x - 6 * sc, y + k * lh - 3 * sc, mw + 12 * sc, lh - 2 * sc, 0, 0, 0, 0, 0, 0xffffff38);
            icon_text_draw(ln[k], x, y + k * lh, s, k == D.ask_sel ? 0xffffffffu : 0xb0b0b0ffu);
        }
    }
    if (D.fade > 0.001f) r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, (u32)(CLAMP(D.fade, 0.0f, 1.0f) * 255.0f));
}
