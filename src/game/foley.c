/* Redbeard's body sounds (16-12): footsteps by surface, jump / landing, water, ladder, doors, lifting - see foley.h.
 * Sounds: sfx/<name>.bra (Kenney + OpenGameArt CC0, imported with tools/tts/import_sfx.py from gamedata/lyd_forslag) and a few
 * ripped LEGO Racers ones (bubbling water, the space base's plastic steps). Its own random numbers: play_rnd's sequence
 * (the reproducible tests) stays as it was. */
#include "foley.h"
#include "spacebase.h"
#include "giga.h"
#include "../platform/platform.h"
#include <stdio.h>
#include <string.h>

enum { ST_GRASS, ST_ROAD, ST_WOOD, ST_SNOW, ST_SAND, ST_HARD, ST_PLASTIC, ST_COUNT };
static const char *const k_stname[ST_COUNT] = {"grass", "road", "wood", "snow", "sand", "stone", "plastic"};
#define MAX_VAR 6

static Sound *g_step[ST_COUNT][MAX_VAR];
static int g_nstep[ST_COUNT];
static Sound *g_splash, *g_splash_out, *g_swim, *g_bub, *g_hop, *g_land, *g_ladder[2], *g_door_open, *g_door_close;
static struct {
    int was_swim, was_ground, was_ladder, was_car, step, stroke, rung, last_var, ch_bub;
    f32 vy, quiet; /* (quiet: no steps for a moment after landing / getting out) */
} F;
static u32 g_rng = 0x51f0e7u;

static f32 frnd(f32 lo, f32 hi) {
    g_rng = g_rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * (f32)(g_rng >> 8) / 16777216.0f;
}

void foley_init(Arena *a, const char *root) {
    static const char *const files[ST_COUNT] = {"step_grass", "step_concrete", "step_wood", "step_snow", "step_sand", "step_rpg", NULL};
    static const int count[ST_COUNT] = {5, 5, 5, 5, 6, 10, 0};
    memset(g_nstep, 0, sizeof g_nstep);
    for (int s = 0; s < ST_COUNT; s++)
        for (int i = 0; files[s] && i < count[s] && g_nstep[s] < MAX_VAR; i++) {
            char p[64];
            snprintf(p, sizeof p, "sfx/%s%d.bra", files[s], i);
            Sound *snd = (s == ST_HARD && i % 2) ? NULL : snd_load(a, root, p); /* (the stone ones are numbered 0, 2, 4 ...) */
            if (snd) g_step[s][g_nstep[s]++] = snd;
        }
    static const char *const plastic[] = {"menudata/c_award4/foot.bra", "menudata/circuit1/shoe.bra", "menudata/circuit1/peg.bra"};
    for (int i = 0; i < 3; i++)
        if ((g_step[ST_PLASTIC][g_nstep[ST_PLASTIC]] = snd_load(a, root, plastic[i]))) g_nstep[ST_PLASTIC]++;
    g_splash = snd_load(a, root, "sfx/splash.bra");
    g_splash_out = snd_load(a, root, "sfx/splash_out.bra");
    g_swim = snd_load(a, root, "sfx/swim.bra");
    g_bub = snd_load(a, root, "gamedata/racec0r0/watflo.bra");
    g_hop = snd_load(a, root, "sfx/hop.bra");
    g_land = snd_load(a, root, "sfx/land.bra");
    g_ladder[0] = snd_load(a, root, "sfx/ladder0.bra");
    g_ladder[1] = snd_load(a, root, "sfx/ladder1.bra");
    g_door_open = snd_load(a, root, "sfx/door_open.bra");
    g_door_close = snd_load(a, root, "sfx/door_close.bra");
    memset(&F, 0, sizeof F);
    F.ch_bub = -1;
    int n = 0;
    for (int s = 0; s < ST_COUNT; s++) n += g_nstep[s];
    LOG("foley: %d footsteps, splash %d swim %d bubbles %d hop %d land %d ladder %d doors %d", n, !!g_splash, !!g_swim, !!g_bub,
        !!g_hop, !!g_land, !!g_ladder[0], !!g_door_open + !!g_door_close);
}

/* what he stands on: the island's terrain (road / sand / grass / steep rock / tunnel), something built (wood up on bridges,
 * piers, platforms; stone floors at ground level), the islets' grass and sand, the Ice Planet's snow, the space base */
static int surface(const World *w, Vec3 pos) {
    if (pos.y > 380.0f) return ST_SNOW; /* (the Ice Planet up in the sky) */
    if (spacebase_underground(w, pos)) return ST_PLASTIC;
    GroundHit g;
    if (!world_ground(w, pos.x, pos.z, pos.y + 1.0f, &g)) return ST_GRASS;
    f32 th = -1e9f;
    Vec3 tn = v3(0, 1, 0);
    int roof = 0, terr = world_terrain_ex(w, pos.x, pos.z, &th, &tn, &roof);
    int mat = 0;
    if (terr && w->gmat && w->hf[0].nx) {
        const HeightField *f = &w->hf[0];
        int ix = (int)((pos.x - f->x0) / f->cell + 0.5f), iz = (int)((pos.z - f->z0) / f->cell + 0.5f);
        if (ix >= 0 && iz >= 0 && ix < f->nx && iz < f->nz) mat = w->gmat[iz * f->nx + ix];
    }
    if (terr && fabsf(g.y - th) < 0.4f) { /* the terrain itself */
        if (roof) return ST_HARD;
        if (mat & 1) return ST_ROAD;
        if (tn.y < 0.62f) return ST_HARD;
        if (th < 2.5f || (mat & 2)) return ST_SAND;
        return ST_GRASS;
    }
    if (g.surf >= 0 && g.surf < w->nsurf && !strcmp(w->surf_names[g.surf], "grass")) return g.y < 3.0f ? ST_SAND : ST_GRASS; /* islets */
    if (terr && g.y - th < 1.5f) return (mat & 1) ? ST_ROAD : ST_HARD; /* the road's surface, kerbs, floors on the ground */
    return ST_WOOD; /* up on something / over the water */
}

static void play_step(const World *w, Vec3 pos, int run) {
    int s = surface(w, pos);
    if (!g_nstep[s]) s = ST_GRASS;
    if (!g_nstep[s]) return;
    int v = (int)frnd(0.0f, (f32)g_nstep[s] - 0.01f);
    if (g_nstep[s] > 1 && v == F.last_var) v = (v + 1) % g_nstep[s]; /* (never the same one twice in a row) */
    F.last_var = v;
    static const f32 k_vol[ST_COUNT] = {0.45f, 0.32f, 0.40f, 0.42f, 0.42f, 0.35f, 0.40f};
    snd_play(g_step[s][v], k_vol[s] * (run ? 1.25f : 1.0f), frnd(0.92f, 1.08f), 0, 0);
    if (TESTENV("BRW_LOGSTEPS")) LOG("step: %s at %.0f %.1f %.0f", k_stname[s], pos.x, pos.y, pos.z);
}

static void bub_stop(void) {
    if (F.ch_bub >= 0) snd_stop(F.ch_bub);
    F.ch_bub = -1;
}

void foley_update(Play *p, f32 dt) {
    PlayerState *pl = p->pl;
    Actor *h = &pl->hero;
    if (pl->in_car || !p->have_hero || giga_active()) { /* (the giant's steps: giga.c) */
        bub_stop();
        F.was_swim = 0, F.was_ground = 1, F.was_car = 1, F.was_ladder = 0;
        return;
    }
    if (F.was_car) { /* just out: start counting from here (no step, landing or splash on the first frame) */
        F.was_car = 0;
        F.was_ground = h->on_ground, F.was_swim = pl->swimming, F.vy = h->vel.y;
        F.step = (int)floorf(h->walk_phase / 3.14159265f);
        F.quiet = 0.3f;
    }
    F.quiet -= dt;
    /* the water */
    if (pl->swimming && !F.was_swim) {
        f32 v = CLAMP(0.55f + -F.vy * 0.012f, 0.55f, 1.0f); /* (a jump from high up: a bigger splash) */
        if (g_splash) snd_play(g_splash, v, frnd(0.95f, 1.05f), 0, 0);
        if (TESTENV("BRW_LOGSTEPS")) LOG("foley: splash in (%.2f)", v);
        F.stroke = (int)floorf(h->anim_time * 4.5f / 3.14159265f);
    } else if (!pl->swimming && F.was_swim && h->vel.y > 5.0f) {
        if (g_splash_out) snd_play(g_splash_out, 0.7f, frnd(0.95f, 1.1f), 0, 0);
        if (TESTENV("BRW_LOGSTEPS")) LOG("foley: splash out");
    }
    if (pl->swimming) {
        int st = (int)floorf(h->anim_time * 4.5f / 3.14159265f); /* (an arm comes round: actor.c's crawl, t * 4.5) */
        if (st != F.stroke && h->speed > 0.5f && g_swim) {
            snd_play(g_swim, 0.5f + h->speed * 0.02f, frnd(0.88f, 1.12f), 0, 0);
            if (TESTENV("BRW_LOGSTEPS")) LOG("foley: stroke");
        }
        F.stroke = st;
        if (g_bub) {
            if (F.ch_bub < 0 || !snd_playing(F.ch_bub)) F.ch_bub = snd_play(g_bub, 0.18f, 1.0f, 0, 1);
            snd_set(F.ch_bub, 0.12f + MIN(h->speed, 13.0f) * 0.012f, 1.0f, 0);
        }
    } else bub_stop();
    /* the ladder: a knock at every rung */
    if (h->on_ladder) {
        int r = (int)floorf(h->pos.y / 3.0f);
        if (F.was_ladder && r != F.rung && g_ladder[r & 1]) snd_play(g_ladder[r & 1], 0.45f, frnd(0.9f, 1.1f), 0, 0);
        F.rung = r;
    }
    F.was_ladder = h->on_ladder;
    /* jump and landing */
    if (!pl->swimming && !h->on_ladder) {
        if (F.was_ground && !h->on_ground && h->vel.y > 8.0f && !F.was_swim && g_hop) {
            snd_play(g_hop, 0.45f, frnd(0.95f, 1.1f), 0, 0);
            if (TESTENV("BRW_LOGSTEPS")) LOG("foley: hop");
        }
        if (!F.was_ground && h->on_ground && F.vy < -9.0f && F.quiet <= 0) {
            if (g_land) snd_play(g_land, CLAMP(0.35f + -F.vy * 0.012f, 0.35f, 0.85f), frnd(0.9f, 1.05f), 0, 0);
            if (TESTENV("BRW_LOGSTEPS")) LOG("foley: land (vy %.1f)", F.vy);
            F.step = (int)floorf(h->walk_phase / 3.14159265f); /* (the landing is the step) */
            F.quiet = 0.12f;
        }
    }
    /* footsteps: one each time a foot comes down (half a walk cycle, actor.c's walk_phase) */
    int step = (int)floorf(h->walk_phase / 3.14159265f);
    if (step != F.step && h->on_ground && !pl->swimming && !h->on_ladder && h->speed > 1.0f && F.quiet <= 0)
        play_step(p->w, h->pos, h->speed > 20.0f);
    F.step = step;
    F.was_swim = pl->swimming;
    F.was_ground = h->on_ground;
    F.vy = h->vel.y;
}

void foley_door(int enter, int heli) {
    if (heli == 2) { /* the dragon: up into / down from the saddle */
        if (g_hop) snd_play(g_hop, 0.55f, enter ? 0.9f : 1.05f, 0, 0);
        return;
    }
    Sound *s = enter ? g_door_close : g_door_open;
    if (s) snd_play(s, 0.6f, heli ? 1.15f : frnd(0.95f, 1.05f), 0, 0);
    F.quiet = 0.3f;
}

void foley_lift(int box) {
    Sound *s = box ? g_land : g_hop;
    if (s) snd_play(s, 0.5f, frnd(0.95f, 1.1f), 0, 0);
}

void foley_splash(f32 vol) {
    if (g_splash) snd_play(g_splash, vol, 0.75f, 0, 0); /* (deeper: something big) */
}
