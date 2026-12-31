#include "combat.h"
#include "../asset/shapes.h"
#include "trophies.h"
#include "../asset/signfont.h"
#include "safe.h"
#include "jetpack.h"
#include "gym.h"
#include "keys.h"
#include "lang.h"

#include <stdio.h>
#include <stdlib.h>

#include "../platform/platform.h"
#include <string.h>

#include "../asset/meshbuild.h"
#include "../asset/arttex.h"
#include "../render/render.h"
#include "carvis.h"
#include "carbuild.h"
#include "atmos.h"
#include "icons.h"
#include "traffic.h"

#define PUNCH_RANGE 3.8f
#define SHOT_RANGE 95.0f
#define GIANT_RANGE 260.0f /* a giant he looks at: hit from so far */
#define LASER_RANGE 110.0f /* the laser beam reaches further than a bullet */

static Model *g_laser_beam, *g_laser_gun;
static Model *g_flamegun;
static Model *g_bottle; /* round 66: the molotov cocktail */
static Model *g_musket, *g_slimegun, *g_freezegun, *g_slime, *g_blob, *g_ice; /* the special guns and what they leave */
static Model *g_puff, *g_gas, *g_spark[4];
static Model *g_pistol, *g_blood, *g_tracer, *g_coin, *g_bow, *g_arrow, *g_marker, *g_fire, *g_smoke, *g_ring;
static Model *g_pu[PU_COUNT]; /* LEGO Racers' power-up brick, one tinted copy per power */
/* which power-ups the fixed spots hold (and turn into when they come back): ammo and double health twice as often */
#define PU_MIX 7
static const int k_pu_mix[PU_MIX] = {PU_AMMO, PU_METAL, PU_SPEED, PU_AMMO, PU_JUMP, PU_METAL, PU_GIANT};
static const char *k_pu_name[PU_COUNT] = {"", "JUMP X15", "SPEED X2", "DOUBLE AMMO", "DOUBLE HEALTH", "GIANT REDBEARD", "SPEAKER", "SLOW TIME", "TORNADO", "JETPACK"};
#define BOMB_BELT_Y 2.9f /* waist height of a minifig above its feet */
static Model *g_spkpack, *g_spkcone; /* round 72: the speaker on his back (cabinet; a cone that pumps to the beat) */
static Model *g_pick, *g_spear, *g_shield[5]; /* 21-12: the islanders' spear; shields: [1] knight, [2] king, [3] Basil, [4] islander */
static Model *g_ammobox, *g_ring_blue, *g_minigun, *g_chest, *g_knife, *g_bazooka, *g_tnt, *g_saw;
static Model *g_jring; /* LEGO Racers' shield ring (common/shein1), tinted: the jump power-up glows round his legs */
static f32 g_jring_r = 1.0f;

/* copy of a (white) model with its vertex colours multiplied by rgb */
static void chests_update(Combat *c, const World *w, Vec3 p, f32 dt);
static void mini_chests(Combat *c, const World *w, Vec3 at, f32 dt);
const World *g_combat_world; /* set by the game (chests are drawn from the world list) */

static Model *tinted(Arena *a, const Model *b, u32 rgb) {
    Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
    BrmVert *v = (BrmVert *)arena_alloc(a, sizeof(BrmVert) * b->h->nverts, 32);
    if (!m || !v) return NULL;
    *m = *b;
    memcpy(v, b->verts, sizeof(BrmVert) * b->h->nverts);
    for (u32 i = 0; i < b->h->nverts; i++) {
        v[i].rgba[0] = (u8)(v[i].rgba[0] * ((rgb >> 16) & 255) / 255);
        v[i].rgba[1] = (u8)(v[i].rgba[1] * ((rgb >> 8) & 255) / 255);
        v[i].rgba[2] = (u8)(v[i].rgba[2] * (rgb & 255) / 255);
    }
    m->verts = v;
    m->gpu = NULL;
    r_model_upload(m, a);
    return m;
}

/* unit sphere, colour from the bottom (c0) to the top (c1), alpha in the top byte */
static Model *sphere(Arena *a, u32 c0, u32 c1, const char *name) {
    MeshBuilder mb;
    mb_begin(&mb, a, 1.2f);
    mb.alpha_rgb = 1;
    enum { SEG = 12, RING = 7 };
    for (int r = 0; r < RING; r++)
        for (int k = 0; k < SEG; k++) {
            Vec3 p[4];
            u32 cc[4];
            f32 uv[8] = {0};
            for (int q = 0; q < 4; q++) {
                int rr = r + (q == 1 || q == 2), kk = k + (q >= 2);
                f32 e = -1.5707963f + 3.14159265f * rr / RING, az = 6.2831853f * kk / SEG;
                p[q] = v3(cosf(e) * cosf(az), sinf(e), cosf(e) * sinf(az));
                f32 t = (f32)rr / RING;
                u32 col = 0;
                for (int s = 0; s < 32; s += 8) col |= (u32)((f32)((c0 >> s) & 255) + ((f32)((c1 >> s) & 255) - (f32)((c0 >> s) & 255)) * t) << s;
                cc[q] = col;
            }
            mb_quad4(&mb, p, uv, cc);
        }
    return mb_finish(&mb, name);
}
#define ARROW_TIME 0.35f

/* round 55h: the Ice Planet chainsaw's sound (synthesized, 0.75 s): a sci-fi motor that revs up - a buzzing saw-tooth
 * motor with the teeth's rattle on it, a laser whine that climbs over it, a phaser-like sweep, then it winds down */
const Sound *combat_saw_sound(Arena *a) {
    enum { RATE = 16000, N = RATE * 3 / 4 };
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    f32 ph1 = 0, ph2 = 0, ph3 = 0, ph4 = 0, lp = 0;
    u32 r = 1234567u;
    for (int i = 0; i < N; i++) {
        f32 t = (f32)i / RATE, k = t / 0.75f;
        f32 rev = k < 0.25f ? k / 0.25f : k < 0.7f ? 1.0f : 1.0f - (k - 0.7f) / 0.3f * 0.6f; /* rev up, hold, wind down */
        f32 env = MIN(1.0f, t / 0.02f) * (k > 0.85f ? (1.0f - k) / 0.15f : 1.0f);
        f32 f_motor = 70.0f + 120.0f * rev + 12.0f * sinf(6.2831853f * 31.0f * t);  /* the motor, a little rough */
        ph1 += f_motor / RATE; ph1 -= floorf(ph1);
        f32 saw = 2.0f * ph1 - 1.0f;
        f32 teeth = 0.5f + 0.5f * sinf(6.2831853f * (45.0f + 85.0f * rev) * t);    /* the chain's teeth rattling */
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f;
        lp += (nz - lp) * 0.25f;
        f32 f_whine = 900.0f + 1900.0f * rev * rev;                                 /* the laser whine */
        ph2 += f_whine / RATE; ph2 -= floorf(ph2);
        ph3 += (f_whine * 1.503f) / RATE; ph3 -= floorf(ph3);
        f32 whine = sinf(6.2831853f * ph2) * 0.6f + sinf(6.2831853f * ph3) * 0.3f;
        ph4 += (300.0f + 2600.0f * (0.5f + 0.5f * sinf(6.2831853f * 7.0f * t))) / RATE; ph4 -= floorf(ph4); /* phaser sweep */
        f32 phaser = (ph4 < 0.5f ? 1.0f : -1.0f) * 0.12f;
        f32 v = saw * (0.45f + 0.35f * teeth) + lp * 0.35f * teeth + whine * 0.28f * rev + phaser * rev;
        v = v / (1.0f + fabsf(v) * 0.6f);                                            /* (soft clip: grit) */
        d[i] = (s16)CLAMP(v * env * 26000.0f, -32000.0f, 32000.0f);
    }
    s->data = d;
    s->n = N;
    s->rate = RATE;
    return s;
}

/* the Ice Planet chainsaw's blade: the buggy's red saw texture -> trans-orange (its teeth keep their alpha) */
static void saw_orange(u8 *px, int n) {
    for (int i = 0; i < n; i++, px += 4) {
        f32 v = MAX(px[0], px[1]);
        px[0] = (u8)MIN(255.0f, 90.0f + v * 0.8f);
        px[1] = (u8)MIN(255.0f, 30.0f + v * 0.45f);
        px[2] = (u8)(v * 0.06f);
        px[3] = (u8)(px[3] * 0.85f);
    }
}

void combat_init(Combat *c, Arena *a, const char *root) {
    MeshBuilder mb;
    {
        Model *brick = model_load(a, root, "gamedata/common/2brk01.brm");
        static const u32 col[PU_COUNT] = {0, 0xe02020, 0x3060ff, 0xffd020, 0xd8dce8, 0x30c040, 0xff50c0, 0x40d8e8, 0x8a6ad8, 0xe07820};
        for (int k = 1; k < PU_COUNT && brick; k++) g_pu[k] = tinted(a, brick, col[k]);
    }
    /* pistol, barrel along +x, grip down; about a minifig hand big */
    mb_begin(&mb, a, 2.0f);
    { /* an old flintlock: a round barrel in a wooden stock, brass at the muzzle and the butt, the cock on top */
        static const f32 st[5][2] = {{0.85f, 0.0f}, {0.85f, 0.14f}, {-0.3f, 0.2f}, {-0.38f, 0.02f}, {-0.1f, -0.1f}};
        static const f32 ck[4][2] = {{-0.16f, 0.3f}, {0.0f, 0.3f}, {-0.1f, 0.62f}, {-0.24f, 0.56f}};
        sh_prof(&mb, st, 5, -0.13f, 0.13f, 0x744C28, 0);
        sh_grip(&mb, 0.05f, 0.12f, 0x744C28);
        sh_rod(&mb, v3(-0.4f, -0.68f, 0), v3(-0.18f, -0.74f, 0), 0.17f, 0.17f, 6, 0xC79A3A, 1);
        sh_rod(&mb, v3(-0.3f, 0.2f, 0), v3(1.36f, 0.2f, 0), 0.15f, 0.115f, 8, 0x4A4D50, 1);
        sh_rod(&mb, v3(1.3f, 0.2f, 0), v3(1.45f, 0.2f, 0), 0.12f, 0.17f, 8, 0xC79A3A, 0);
        sh_rod(&mb, v3(1.45f, 0.2f, 0), v3(1.455f, 0.2f, 0), 0.08f, 0.08f, 6, 0x101112, 0);
        sh_prof(&mb, ck, 4, -0.05f, 0.05f, 0x2E3032, 0);
        sh_rod(&mb, v3(0.1f, -0.08f, 0), v3(0.34f, -0.24f, 0), 0.035f, 0.035f, 4, 0xC79A3A, 0);
        sh_rod(&mb, v3(0.34f, -0.24f, 0), v3(0.48f, -0.02f, 0), 0.035f, 0.035f, 4, 0xC79A3A, 0);
    }
    g_pistol = mb_finish(&mb, "pistol");
    mb_begin(&mb, a, 3.0f); /* laser gun: grey body, a long barrel, green emitter and power cells, along +x */
    {
        static const f32 bd[6][2] = {{1.3f, 0.06f}, {1.5f, 0.2f}, {1.3f, 0.42f}, {-0.3f, 0.48f}, {-0.55f, 0.3f}, {-0.35f, -0.04f}};
        sh_prof(&mb, bd, 6, -0.18f, 0.18f, 0x8C8E8C, 0);
        sh_grip(&mb, 0.0f, 0.13f, 0x232325);
        sh_rod(&mb, v3(1.35f, 0.22f, 0), v3(2.5f, 0.22f, 0), 0.13f, 0.09f, 8, 0x4A4D50, 0);
        for (int k = 0; k < 3; k++) sh_rod(&mb, v3(1.6f + 0.28f * k, 0.22f, 0), v3(1.68f + 0.28f * k, 0.22f, 0), 0.2f, 0.2f, 8, 0x8C8E8C, 1); /* cooling rings */
        sh_rod(&mb, v3(2.45f, 0.22f, 0), v3(2.6f, 0.22f, 0), 0.1f, 0.2f, 8, 0x4A4D50, 0);
        sh_ball(&mb, v3(2.62f, 0.22f, 0), 0.14f, 0.14f, 7, 0x4CE070);
        sh_rod(&mb, v3(-0.1f, 0.58f, 0), v3(0.95f, 0.58f, 0), 0.13f, 0.13f, 7, 0x4CE070, 1); /* the power cell */
        for (int k = 0; k < 2; k++) sh_rod(&mb, v3(-0.18f + 1.05f * k, 0.58f, 0), v3(-0.04f + 1.05f * k, 0.58f, 0), 0.16f, 0.16f, 7, 0x4A4D50, 1);
    }
    g_laser_gun = mb_finish(&mb, "laser gun");
    mb_begin(&mb, a, 4.0f); /* the pirate musket: a long black barrel on a brown stock, along +x */
    {
        static const f32 bt[5][2] = {{-0.25f, -0.2f}, {-0.1f, 0.14f}, {-0.45f, 0.12f}, {-1.25f, -0.08f}, {-1.3f, -0.52f}};
        static const f32 fs[4][2] = {{2.2f, -0.02f}, {2.2f, 0.1f}, {-0.25f, 0.14f}, {-0.25f, -0.2f}};
        static const f32 ck[4][2] = {{-0.1f, 0.2f}, {0.08f, 0.2f}, {-0.02f, 0.54f}, {-0.18f, 0.48f}};
        sh_prof(&mb, bt, 5, -0.13f, 0.13f, 0x744C28, 0);
        sh_prof(&mb, fs, 4, -0.11f, 0.11f, 0x80552C, 0);
        sh_rod(&mb, v3(-0.2f, 0.17f, 0), v3(3.4f, 0.13f, 0), 0.13f, 0.09f, 7, 0x3A3C3E, 0);
        for (int k = 0; k < 2; k++) sh_rod(&mb, v3(0.9f + 1.0f * k, 0.1f, 0), v3(1.02f + 1.0f * k, 0.1f, 0), 0.17f, 0.17f, 7, 0xC79A3A, 1); /* brass bands */
        sh_rod(&mb, v3(3.25f, 0.13f, 0), v3(3.5f, 0.13f, 0), 0.1f, 0.2f, 8, 0xC79A3A, 0);
        sh_rod(&mb, v3(3.5f, 0.13f, 0), v3(3.505f, 0.13f, 0), 0.11f, 0.11f, 6, 0x101112, 0);
        sh_prof(&mb, ck, 4, -0.05f, 0.05f, 0x2E3032, 0);
        sh_rod(&mb, v3(-0.15f, -0.2f, 0), v3(0.05f, -0.4f, 0), 0.035f, 0.035f, 4, 0xC79A3A, 0);
        sh_rod(&mb, v3(0.05f, -0.4f, 0), v3(0.3f, -0.14f, 0), 0.035f, 0.035f, 4, 0xC79A3A, 0);
    }
    g_musket = mb_finish(&mb, "musket");
    mb_begin(&mb, a, 3.0f); /* slime gun: green, a fat nozzle and a bubble tank on top */
    {
        static const f32 bd[6][2] = {{1.2f, 0.0f}, {1.35f, 0.2f}, {1.2f, 0.42f}, {-0.3f, 0.46f}, {-0.5f, 0.25f}, {-0.35f, -0.04f}};
        sh_prof(&mb, bd, 6, -0.19f, 0.19f, 0x2C6238, 0);
        sh_grip(&mb, 0.0f, 0.13f, 0x232325);
        sh_rod(&mb, v3(1.2f, 0.2f, 0), v3(1.6f, 0.2f, 0), 0.17f, 0.15f, 8, 0x4A4D50, 0);
        sh_rod(&mb, v3(1.6f, 0.2f, 0), v3(1.95f, 0.2f, 0), 0.15f, 0.29f, 8, 0x4A4D50, 0); /* a trumpet */
        sh_rod(&mb, v3(1.95f, 0.2f, 0), v3(1.96f, 0.2f, 0), 0.22f, 0.22f, 8, 0x9CC83A, 0);
        sh_turn(&mb, v3(0.35f, 0.42f, 0), 8, 0.2f, 0.2f, 0.12f, 0x4A4D50, 0);
        sh_ball(&mb, v3(0.35f, 0.82f, 0), 0.36f, 0.34f, 9, 0x9CC83A); /* the tank */
        sh_turn(&mb, v3(0.35f, 1.12f, 0), 7, 0.13f, 0.1f, 0.12f, 0x4A4D50, 1);
    }
    g_slimegun = mb_finish(&mb, "slime gun");
    mb_begin(&mb, a, 3.0f); /* freeze gun: white and ice blue, a frosty tip */
    {
        static const f32 bd[6][2] = {{1.2f, 0.02f}, {1.4f, 0.2f}, {1.2f, 0.42f}, {-0.3f, 0.46f}, {-0.5f, 0.25f}, {-0.35f, -0.04f}};
        sh_prof(&mb, bd, 6, -0.18f, 0.18f, 0xE8E6DC, 0);
        sh_grip(&mb, 0.0f, 0.13f, 0x24508C);
        sh_rod(&mb, v3(1.3f, 0.21f, 0), v3(2.15f, 0.21f, 0), 0.14f, 0.1f, 8, 0x8C8E8C, 0);
        sh_rod(&mb, v3(2.05f, 0.21f, 0), v3(2.25f, 0.21f, 0), 0.12f, 0.24f, 8, 0x24508C, 0);
        for (int k = 0; k < 5; k++) { /* ice grown out of the nozzle */
            f32 an = 1.2566f * k, r = k ? 0.13f : 0.0f;
            sh_rod(&mb, v3(2.2f, 0.21f + sinf(an) * r, cosf(an) * r), v3(k ? 2.5f : 2.72f, 0.21f + sinf(an) * r * 2.0f, cosf(an) * r * 2.0f), 0.085f, 0.005f, 4, k & 1 ? 0xB8DCF0 : 0xD8ECF8, 0);
        }
        sh_rod(&mb, v3(-0.15f, 0.6f, 0), v3(0.85f, 0.6f, 0), 0.17f, 0.17f, 8, 0x8CC0E0, 1); /* the cold bottle */
        sh_ball(&mb, v3(0.85f, 0.6f, 0), 0.17f, 0.17f, 8, 0x8CC0E0);
        sh_rod(&mb, v3(-0.3f, 0.6f, 0), v3(-0.12f, 0.6f, 0), 0.08f, 0.12f, 6, 0x4A4D50, 1);
    }
    g_freezegun = mb_finish(&mb, "freeze gun");
    mb_begin(&mb, a, 3.0f); /* flamethrower (round 47): red tank on top, a long black nozzle with a brass tip, along +x */
    {
        static const f32 bd[5][2] = {{1.0f, 0.02f}, {1.1f, 0.3f}, {-0.3f, 0.4f}, {-0.5f, 0.2f}, {-0.35f, -0.04f}};
        sh_prof(&mb, bd, 5, -0.17f, 0.17f, 0x4A4D50, 0);
        sh_grip(&mb, 0.0f, 0.13f, 0x232325);
        for (int s = -1; s <= 1; s += 2) { /* two red bottles, side by side */
            sh_rod(&mb, v3(-0.3f, 0.6f, 0.18f * s), v3(0.7f, 0.6f, 0.18f * s), 0.19f, 0.19f, 8, 0xA8261C, 1);
            sh_ball(&mb, v3(0.7f, 0.6f, 0.18f * s), 0.19f, 0.19f, 8, 0xA8261C);
            sh_rod(&mb, v3(0.85f, 0.6f, 0.18f * s), v3(1.0f, 0.4f, 0.06f * s), 0.06f, 0.06f, 5, 0xC79A3A, 0);
        }
        sh_rod(&mb, v3(1.0f, 0.2f, 0), v3(2.4f, 0.2f, 0), 0.1f, 0.08f, 7, 0x2E3032, 0);
        sh_rod(&mb, v3(1.25f, 0.2f, 0), v3(1.75f, 0.2f, 0), 0.16f, 0.16f, 7, 0x744C28, 1); /* a wooden hold */
        sh_rod(&mb, v3(2.35f, 0.2f, 0), v3(2.65f, 0.2f, 0), 0.1f, 0.21f, 8, 0xC79A3A, 0);
        sh_rod(&mb, v3(2.65f, 0.2f, 0), v3(2.655f, 0.2f, 0), 0.15f, 0.15f, 7, 0x101112, 0);
        sh_rod(&mb, v3(2.0f, 0.02f, 0), v3(2.6f, 0.02f, 0), 0.03f, 0.03f, 4, 0xC79A3A, 0); /* the pilot light's pipe */
    }
    g_flamegun = mb_finish(&mb, "flamethrower");
    mb_begin(&mb, a, 1.6f); /* a slime puddle (round 41: a thick layer of gel): a low dome on top, sides going down 1 into the
                             * ground (scaled per puddle to reach under the lowest point), bright green, see-through, wobbly rim */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 14; k++) {
        f32 a0 = 6.2831853f * k / 14, a1 = 6.2831853f * (k + 1) / 14;
        f32 r0 = 0.85f + 0.15f * sinf(k * 1.7f), r1 = 0.85f + 0.15f * sinf((k + 1) * 1.7f);
        if (k == 13) r1 = 0.85f;
        Vec3 top[4] = {v3(0, 0.35f, 0), v3(cosf(a0) * r0, 0, sinf(a0) * r0), v3(cosf(a1) * r1, 0, sinf(a1) * r1), v3(0, 0.35f, 0)};
        u32 tc[4] = {0xe868f038, 0xd848c828, 0xd848c828, 0xe868f038};
        f32 uv[8] = {0};
        mb_quad4(&mb, top, uv, tc);
        Vec3 side[4] = {v3(cosf(a0) * r0, 0, sinf(a0) * r0), v3(cosf(a0) * r0 * 0.96f, -1.0f, sinf(a0) * r0 * 0.96f),
                        v3(cosf(a1) * r1 * 0.96f, -1.0f, sinf(a1) * r1 * 0.96f), v3(cosf(a1) * r1, 0, sinf(a1) * r1)};
        u32 sc[4] = {0xd840b020, 0xd8287818, 0xd8287818, 0xd840b020};
        mb_quad4(&mb, side, uv, sc);
    }
    g_slime = mb_finish(&mb, "slime");
    mb_begin(&mb, a, 1.0f);
    sh_ball(&mb, v3(0, 0, 0), 0.5f, 0.45f, 7, 0x60C838);
    g_blob = mb_finish(&mb, "slime blob");
    mb_begin(&mb, a, 1.0f); /* a green bottle with a white rag in its neck (held in the hand: y up from the fist) */
    sh_turn(&mb, v3(0, 0, 0), 8, 0.22f, 0.23f, 0.48f, 0x2C6238, 0);
    sh_turn(&mb, v3(0, 0.48f, 0), 8, 0.23f, 0.09f, 0.16f, 0x357442, 0);
    sh_turn(&mb, v3(0, 0.64f, 0), 6, 0.08f, 0.08f, 0.2f, 0x2C6238, 1);
    sh_turn(&mb, v3(0, 0.8f, 0), 6, 0.1f, 0.05f, 0.12f, 0xE8E6DC, 0);
    sh_rod(&mb, v3(0, 0.86f, 0), v3(0.14f, 1.06f, 0.04f), 0.07f, 0.015f, 4, 0xE8E6DC, 0);
    g_bottle = mb_finish(&mb, "molotov");
    mb_begin(&mb, a, 6.0f); /* an ice block (see-through) round a frozen person (extent > its 4.6 height!) */
    mb.alpha_rgb = 1;
    {
        Vec3 n = v3(-1.3f, 0, -1.3f), x = v3(1.3f, 4.6f, 1.3f);
        Vec3 cn[8] = {v3(n.x, n.y, n.z), v3(x.x, n.y, n.z), v3(x.x, n.y, x.z), v3(n.x, n.y, x.z),
                      v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z)};
        static const int fq[6][4] = {{0, 1, 2, 3}, {4, 7, 6, 5}, {0, 4, 5, 1}, {1, 5, 6, 2}, {2, 6, 7, 3}, {3, 7, 4, 0}};
        for (int fc = 0; fc < 6; fc++) {
            Vec3 p[4] = {cn[fq[fc][0]], cn[fq[fc][1]], cn[fq[fc][2]], cn[fq[fc][3]]};
            u32 cc[4] = {0x70b8e0ff, 0x60a8d8f8, 0x70b8e0ff, 0x60a8d8f8}; /* (round 52: clearer - you see who is inside) */
            f32 uv[8] = {0};
            mb_quad4(&mb, p, uv, cc);
            Vec3 b[4] = {p[3], p[2], p[1], p[0]}; /* (both faces) */
            mb_quad4(&mb, b, uv, cc);
        }
    }
    g_ice = mb_finish(&mb, "ice block");
    mb_begin(&mb, a, 4.0f); /* the sword (like the car-builder's sword brick): blade along +x */
    {
        static const f32 bl[5][2] = {{0.15f, 0.0f}, {2.75f, 0.03f}, {3.3f, 0.18f}, {2.75f, 0.33f}, {0.15f, 0.36f}};
        static const f32 fu[4][2] = {{0.15f, 0.13f}, {2.4f, 0.16f}, {2.4f, 0.2f}, {0.15f, 0.23f}};
        sh_prof(&mb, bl, 5, -0.045f, 0.045f, 0xC4C8CC, 0);
        sh_prof(&mb, fu, 4, -0.055f, 0.055f, 0x8C8E92, 0); /* the groove */
        for (int s = -1; s <= 1; s += 2) { /* the guard, bent towards the blade, a knob at each end */
            sh_rod(&mb, v3(0.05f, 0.18f, 0), v3(0.2f, 0.18f + 0.5f * s, 0), 0.11f, 0.07f, 6, 0xC79A3A, 0);
            sh_ball(&mb, v3(0.2f, 0.18f + 0.52f * s, 0), 0.1f, 0.1f, 6, 0xC79A3A);
        }
        sh_rod(&mb, v3(0.05f, 0.18f, 0), v3(-0.82f, 0.18f, 0), 0.1f, 0.12f, 7, 0x5E3F26, 0);
        for (int k = 0; k < 3; k++) sh_rod(&mb, v3(-0.15f - 0.24f * k, 0.18f, 0), v3(-0.2f - 0.24f * k, 0.18f, 0), 0.13f, 0.13f, 7, 0x3E2A1A, 1);
        sh_ball(&mb, v3(-0.92f, 0.18f, 0), 0.17f, 0.17f, 7, 0xC79A3A);
    }
    g_knife = mb_finish(&mb, "sword");
    /* 21-12: LR's Spear brick without its holder, the knights'/king's/Basil's shield bricks without their block */
    g_spear = carbuild_brick_cut(a, "Spear", "brown", 1, 1.0f);
    g_pick = carbuild_brick_cut(a, "sdsrtax1", "ltgray", 3, 0.9f); /* 21-12: the mine's pickaxe, without its block */
    g_shield[1] = carbuild_brick_cut(a, "sa0011", "ltgray", 2, 0.95f);
    g_shield[2] = carbuild_brick_cut(a, "sa0010", "ltgray", 2, 0.95f);
    g_shield[3] = carbuild_brick_cut(a, "Sshield2", "dkgray", 2, 0.95f);
    if (mb_begin(&mb, a, 3.0f)) { /* the islanders' own shield: the low-res tribal shield picture (tools/art/tribal_shield.png, the
                                   * one painted on their hut - see-through round it), facing +x; the back the same shape, dark */
        const f32 W = 0.85f, Hh = 1.15f;
        mb_texture(&mb, art_tex(ART_SHIELD));
        mb_quad_uv(&mb, v3(0.06f, -Hh, -W), v3(0.06f, Hh, -W), v3(0.06f, Hh, W), v3(0.06f, -Hh, W), 1, 1, 0, 0, 0xffffff, 1.0f);
        mb_quad_uv(&mb, v3(-0.06f, -Hh, W), v3(-0.06f, Hh, W), v3(-0.06f, Hh, -W), v3(-0.06f, -Hh, -W), 0, 1, 1, 0, 0x4a3426, 1.0f);
        g_shield[4] = mb_finish(&mb, "islander shield");
    }
    if (mb_begin(&mb, a, 6.0f)) { /* round 55h: the Ice Planet chainsaw (LEGO's trans-orange blade on a blue body with a grip out to
                                   * each side, held in both hands): body round the origin, blade along +x; the blade = the ice
                                   * buggy's saw texture (racec1r3/ippsaw), made orange and see-through */
        mb.alpha_rgb = 1;
        const u32 B = 0xFF24508C, DB = 0xFF1A3860, O = 0xFFE08A28;
        static const f32 bd[6][2] = {{0.9f, -0.2f}, {0.9f, 0.2f}, {0.5f, 0.36f}, {-0.6f, 0.36f}, {-0.9f, 0.05f}, {-0.6f, -0.32f}};
        sh_prof(&mb, bd, 6, -0.28f, 0.28f, B, 0);
        sh_rod(&mb, v3(-0.8f, 0, 0), v3(-1.15f, 0, 0), 0.2f, 0.16f, 7, DB, 0); /* the exhaust */
        sh_rod(&mb, v3(-0.15f, 0.36f, 0), v3(-0.15f, 0.5f, 0), 0.14f, 0.12f, 7, DB, 0);
        for (int s2 = -1; s2 <= 1; s2 += 2) { /* the two grips, out to the sides, with knobs at the ends */
            sh_rod(&mb, v3(0, 0, 0.25f * s2), v3(0, 0, 1.08f * s2), 0.13f, 0.13f, 7, B, 0);
            sh_rod(&mb, v3(0, 0, 1.05f * s2), v3(0, 0, 1.2f * s2), 0.2f, 0.17f, 7, DB, 1);
        }
        sh_rod(&mb, v3(0.85f, 0, 0), v3(1.25f, 0, 0), 0.25f, 0.18f, 8, O, 0);     /* the blade's mount */
        mb_texture(&mb, texcache_get_mapped("gamedata/racec1r3/ippsaw.brt", saw_orange));
        Vec3 q[4] = {v3(1.1f, -0.62f, 0), v3(4.2f, -0.62f, 0), v3(4.2f, 0.62f, 0), v3(1.1f, 0.62f, 0)};
        f32 uv[8] = {1, 0, 0, 0, 0, 1, 1, 1}; /* (the texture: the round tip at u 0, the mount at u 1) */
        u32 c[4] = {0xD8FFFFFF, 0xD8FFFFFF, 0xD8FFFFFF, 0xD8FFFFFF};
        mb_quad4(&mb, q, uv, c);
        Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
        f32 uv2[8] = {1, 0, 1, 1, 0, 1, 0, 0};
        mb_quad4(&mb, q2, uv2, c);
        mb_texture(&mb, 0);
        g_saw = mb_finish(&mb, "chainsaw");
    }
    mb_begin(&mb, a, 3.0f); /* dynamite belt: red sticks round the waist on a black belt, a timer with a red light */
    mb_box(&mb, v3(-0.75f, -0.1f, -1.12f), v3(0.75f, 0.25f, 1.12f), 0x232325);
    for (int k = 0; k < 5; k++) {
        f32 z = -0.9f + k * 0.45f;
        sh_turn(&mb, v3(0.85f, -0.45f, z), 7, 0.19f, 0.19f, 1.2f, 0xA8261C, 1); /* front */
        sh_rod(&mb, v3(0.85f, 0.75f, z), v3(0.95f, 1.0f, z + 0.06f), 0.03f, 0.02f, 4, 0xE8E6DC, 0); /* fuse */
        sh_turn(&mb, v3(-0.85f, -0.45f, z), 7, 0.19f, 0.19f, 1.2f, 0xA8261C, 1); /* back */
    }
    mb_box(&mb, v3(0.98f, 0.0f, -0.3f), v3(1.12f, 0.45f, 0.3f), 0x4A4D50);   /* the timer */
    sh_rod(&mb, v3(1.1f, 0.24f, -0.13f), v3(1.16f, 0.24f, -0.13f), 0.1f, 0.08f, 6, 0xE03020, 0); /* its lights */
    sh_rod(&mb, v3(1.1f, 0.24f, 0.13f), v3(1.16f, 0.24f, 0.13f), 0.1f, 0.08f, 6, 0x4CE070, 0);
    g_tnt = mb_finish(&mb, "dynamite belt");
    mb_begin(&mb, a, 3.0f); /* bazooka: a green tube on the shoulder, along +x */
    {
        static const f32 si[4][2] = {{0.2f, 0.3f}, {0.8f, 0.3f}, {0.72f, 0.62f}, {0.3f, 0.62f}};
        static const f32 gr[4][2] = {{0.42f, -0.3f}, {0.1f, -0.3f}, {-0.04f, -1.0f}, {0.24f, -1.0f}};
        sh_rod(&mb, v3(-1.45f, 0, 0), v3(2.25f, 0, 0), 0.34f, 0.34f, 10, 0x4A5A36, 0);
        sh_rod(&mb, v3(2.2f, 0, 0), v3(2.6f, 0, 0), 0.36f, 0.48f, 10, 0x2E3032, 0); /* the muzzle flares, a dark hole */
        sh_rod(&mb, v3(2.6f, 0, 0), v3(2.605f, 0, 0), 0.36f, 0.36f, 10, 0x0C0D0E, 0);
        sh_rod(&mb, v3(-1.4f, 0, 0), v3(-1.8f, 0, 0), 0.34f, 0.46f, 10, 0x2E3032, 0);
        sh_rod(&mb, v3(-1.8f, 0, 0), v3(-1.805f, 0, 0), 0.32f, 0.32f, 10, 0x0C0D0E, 0);
        for (int k = 0; k < 2; k++) sh_rod(&mb, v3(-0.6f + 1.9f * k, 0, 0), v3(-0.45f + 1.9f * k, 0, 0), 0.38f, 0.38f, 10, 0xC2A878, 1); /* two bands */
        sh_prof(&mb, gr, 4, -0.11f, 0.11f, 0x2E3032, 0); /* grip */
        sh_prof(&mb, si, 4, -0.08f, 0.08f, 0x2E3032, 0); /* sight */
    }
    g_bazooka = mb_finish(&mb, "bazooka");
    /* blood pool: dark red soft disc */
    mb_begin(&mb, a, 1.2f);
    mb.alpha_rgb = 1;
    for (int k = 0; k < 14; k++) {
        f32 a0 = 6.2831853f * k / 14, a1 = 6.2831853f * (k + 1) / 14;
        f32 r0 = 0.75f + 0.25f * sinf(k * 2.3f), r1 = 0.75f + 0.25f * sinf((k + 1) * 2.3f); /* irregular rim */
        if (k == 13) r1 = 0.75f;
        Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0) * r0, 0, sinf(a0) * r0), v3(cosf(a1) * r1, 0, sinf(a1) * r1), v3(0, 0, 0)};
        u32 cc[4] = {0xe0700808, 0xb0580404, 0xb0580404, 0xe0700808};
        f32 uv[8] = {0};
        mb_quad4(&mb, p, uv, cc);
    }
    g_blood = mb_finish(&mb, "blood");
    /* tracer: unit box along +x */
    mb_begin(&mb, a, 1.2f);
    mb.alpha_rgb = 1;
    {
        u32 y = 0xc0fff080;
        Vec3 n = v3(0, -0.5f, -0.5f), x = v3(1, 0.5f, 0.5f);
        Vec3 q[4][4] = {{v3(n.x, x.y, n.z), v3(n.x, x.y, x.z), v3(x.x, x.y, x.z), v3(x.x, x.y, n.z)},
                        {v3(n.x, n.y, n.z), v3(x.x, n.y, n.z), v3(x.x, n.y, x.z), v3(n.x, n.y, x.z)},
                        {v3(n.x, n.y, x.z), v3(x.x, n.y, x.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z)},
                        {v3(n.x, n.y, n.z), v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, n.y, n.z)}};
        u32 cc[4] = {y, y, y, y};
        f32 uv[8] = {0};
        for (int f = 0; f < 4; f++) mb_quad4(&mb, q[f], uv, cc);
    }
    g_tracer = mb_finish(&mb, "tracer");
    mb_begin(&mb, a, 1.2f); /* laser beam: the same unit box, bright green */
    mb.alpha_rgb = 1;
    {
        u32 y = 0xe040ff60;
        Vec3 n = v3(0, -0.5f, -0.5f), x = v3(1, 0.5f, 0.5f);
        Vec3 q[4][4] = {{v3(n.x, x.y, n.z), v3(n.x, x.y, x.z), v3(x.x, x.y, x.z), v3(x.x, x.y, n.z)},
                        {v3(n.x, n.y, n.z), v3(x.x, n.y, n.z), v3(x.x, n.y, x.z), v3(n.x, n.y, x.z)},
                        {v3(n.x, n.y, x.z), v3(x.x, n.y, x.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z)},
                        {v3(n.x, n.y, n.z), v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, n.y, n.z)}};
        u32 cc[4] = {y, y, y, y};
        f32 uv[8] = {0};
        for (int f = 0; f < 4; f++) mb_quad4(&mb, q[f], uv, cc);
    }
    g_laser_beam = mb_finish(&mb, "laser beam");
    mb_begin(&mb, a, 1.5f); /* the gold coin, standing on its edge */
#ifdef __3DS__
    sh_coin(&mb, v3(0, 0, 0), 0.95f, 0.17f, 14);
#else
    sh_coin(&mb, v3(0, 0, 0), 0.95f, 0.17f, 24);
#endif
    g_coin = mb_finish(&mb, "coin");
    /* bow: a bent stave (along y) with a string, held at the grip; arrow: shaft along +x */
    mb_begin(&mb, a, 3.0f);
    {
        static const f32 bx[9] = {-0.62f, -0.42f, 0.02f, 0.34f, 0.44f, 0.34f, 0.02f, -0.42f, -0.62f}, by[9] = {-2.5f, -2.3f, -1.5f, -0.6f, 0, 0.6f, 1.5f, 2.3f, 2.5f};
        for (int k = 0; k < 8; k++) { /* thickest at the grip, the tips bent back */
            f32 r0 = 0.15f - 0.034f * fabsf(by[k]), r1 = 0.15f - 0.034f * fabsf(by[k + 1]);
            sh_rod(&mb, v3(bx[k], by[k], 0), v3(bx[k + 1], by[k + 1], 0), r0, r1, 6, 0x744C28, 0);
        }
        sh_rod(&mb, v3(0.36f, -0.34f, 0), v3(0.36f, 0.34f, 0), 0.18f, 0.18f, 6, 0x3E2A1A, 1); /* leather round the grip */
        sh_rod(&mb, v3(-0.44f, -2.3f, 0), v3(-0.44f, 2.3f, 0), 0.025f, 0.025f, 4, 0xE8E6DC, 0);
    }
    g_bow = mb_finish(&mb, "bow");
    mb_begin(&mb, a, 3.0f);
    sh_rod(&mb, v3(-1.6f, 0, 0), v3(1.25f, 0, 0), 0.055f, 0.055f, 5, 0xA07848, 1);
    sh_rod(&mb, v3(1.15f, 0, 0), v3(1.65f, 0, 0), 0.15f, 0.005f, 4, 0x8C8E8C, 1); /* tip */
    for (int k = 0; k < 3; k++) { /* three feathers */
        f32 an = 1.5708f + 2.0944f * k, y = sinf(an), z = cosf(an);
        Vec3 p[4] = {v3(-1.05f, y * 0.04f, z * 0.04f), v3(-1.3f, y * 0.26f, z * 0.26f), v3(-1.72f, y * 0.26f, z * 0.26f), v3(-1.58f, y * 0.04f, z * 0.04f)};
        mb_quad(&mb, p[0], p[1], p[2], p[3], k ? 0xE8E6DC : 0xA8261C, 1.0f), mb_quad(&mb, p[3], p[2], p[1], p[0], k ? 0xE8E6DC : 0xA8261C, 0.9f);
    }
    g_arrow = mb_finish(&mb, "arrow");
    /* marker: a fat arrow pointing down (shaft + head), double sided */
    mb_begin(&mb, a, 3.0f);
    mb_box(&mb, v3(-0.5f, 1.2f, -0.25f), v3(0.5f, 2.8f, 0.25f), 0xF2CD37);
    for (int k = 0; k < 4; k++) { /* pyramid head */
        f32 a0 = k * 1.5707963f, a1 = a0 + 1.5707963f;
        Vec3 t = v3(0, 0, 0), p0 = v3(cosf(a0) * 1.3f, 1.3f, sinf(a0) * 1.3f), p1 = v3(cosf(a1) * 1.3f, 1.3f, sinf(a1) * 1.3f);
        mb_quad(&mb, t, p0, p1, t, 0xF2CD37, 0.8f + 0.1f * k);
    }
    g_marker = mb_finish(&mb, "marker");
    { /* minigun: six barrels round a drum, a handle on top, along +x */
        mb_begin(&mb, a, 4.0f);
        static const f32 bk[5][2] = {{-1.0f, -0.55f}, {-0.1f, -0.55f}, {-0.1f, -1.25f}, {-0.85f, -1.4f}, {-1.05f, -1.2f}};
        f32 ab[5][2];
        for (int k = 0; k < 5; k++) ab[k][0] = bk[4 - k][0], ab[k][1] = bk[4 - k][1]; /* (anticlockwise) */
        sh_rod(&mb, v3(-1.2f, 0, 0), v3(0.35f, 0, 0), 0.56f, 0.6f, 10, 0x3A3C3E, 1);
        sh_rod(&mb, v3(0.3f, 0, 0), v3(0.55f, 0, 0), 0.6f, 0.46f, 10, 0x2A2C2E, 0);
        sh_rod(&mb, v3(-1.2f, 0, 0), v3(-1.42f, 0, 0), 0.42f, 0.28f, 8, 0x2A2C2E, 0);
        sh_rod(&mb, v3(-0.5f, 0, 0), v3(-0.38f, 0, 0), 0.62f, 0.62f, 10, 0xC79A3A, 1);
        sh_barrels(&mb, 0.4f, 3.0f, 0, 0.36f, 0.11f, 1.35f, 2.6f);
        sh_rod(&mb, v3(-0.75f, 0.5f, 0), v3(-0.65f, 1.1f, 0), 0.09f, 0.09f, 6, 0x2A2C2E, 0); /* the handle */
        sh_rod(&mb, v3(0.25f, 0.5f, 0), v3(0.15f, 1.1f, 0), 0.09f, 0.09f, 6, 0x2A2C2E, 0);
        sh_rod(&mb, v3(-0.72f, 1.1f, 0), v3(0.22f, 1.1f, 0), 0.13f, 0.13f, 7, 0x5E3F26, 1);
        sh_prof(&mb, ab, 5, -0.36f, 0.36f, 0x4A5A36, 0); /* ammo box */
        g_minigun = mb_finish(&mb, "minigun");
    }
    { /* green ammo crate worn on the back, "AMMO" in yellow on the back face (-x) */
        mb_begin(&mb, a, 3.0f);
        mb_box(&mb, v3(-0.9f, -1.2f, -1.3f), v3(0.9f, 1.2f, 1.3f), 0x4A5A36);
        mb_box(&mb, v3(-0.95f, 1.05f, -1.35f), v3(0.95f, 1.25f, 1.35f), 0x38462A); /* lid */
        mb_box(&mb, v3(-0.1f, 0.9f, -1.5f), v3(0.6f, 1.1f, -1.3f), 0x1b1b1b);    /* straps */
        mb_box(&mb, v3(-0.1f, 0.9f, 1.3f), v3(0.6f, 1.1f, 1.5f), 0x1b1b1b);
        sign_text(&mb, SF_SANS, "AMMO", v3(-0.92f, 0.05f, 0), v3(0, 0, 1), v3(0, 1, 0), 0.75f, 2.2f, 0xD9A52B);
        g_ammobox = mb_finish(&mb, "ammo box");
    }
    g_chest = model_load(a, root, "gamedata/racec1r1/titches.brm"); /* LEGO Racers' treasure chest (the dungeon's reward - 22-12: the world's are money safes) */
    { /* round 72: a black speaker cabinet on his back, pink trim; the cones face backwards (-x) and are drawn on their own */
        mb_begin(&mb, a, 3.0f);
        mb_box(&mb, v3(-0.55f, -1.35f, -0.95f), v3(0.55f, 1.35f, 0.95f), 0x1b1b1e);
        mb_box(&mb, v3(-0.6f, 1.3f, -1.0f), v3(0.6f, 1.45f, 1.0f), 0xff50c0);   /* pink edges */
        mb_box(&mb, v3(-0.6f, -1.45f, -1.0f), v3(0.6f, -1.3f, 1.0f), 0xff50c0);
        mb_box(&mb, v3(-0.1f, 0.9f, -1.1f), v3(0.5f, 1.1f, -0.95f), 0x3a3a3a); /* straps */
        mb_box(&mb, v3(-0.1f, 0.9f, 0.95f), v3(0.5f, 1.1f, 1.1f), 0x3a3a3a);
        g_spkpack = mb_finish(&mb, "speaker pack");
        mb_begin(&mb, a, 2.0f); /* a speaker cone facing -x: rim, cone, dust cap (x 0 = the cabinet's face) */
        sh_rod(&mb, v3(0, 0, 0), v3(-0.1f, 0, 0), 0.62f, 0.6f, 12, 0x6A6C70, 0);
        sh_rod(&mb, v3(-0.1f, 0, 0), v3(-0.16f, 0, 0), 0.54f, 0.46f, 12, 0x232325, 0);
        sh_rod(&mb, v3(-0.16f, 0, 0), v3(-0.2f, 0, 0), 0.36f, 0.3f, 10, 0x3A3C3E, 0);
        sh_ball(&mb, v3(-0.2f, 0, 0), 0.15f, 0.15f, 8, 0xA8AAAC);
        g_spkcone = mb_finish(&mb, "speaker cone");
    }
    g_fire = sphere(a, 0xe0ff7010, 0xd0fff060, "fireball");
    g_smoke = sphere(a, 0xb0302824, 0xa0706860, "smoke");
    g_puff = sphere(a, 0xd0f4f4f8, 0x80ffffff, "white puff");
    g_gas = sphere(a, 0xd05a9a20, 0x80a8e040, "green cloud");
    for (int k = 0; k < 4; k++) { /* sparkles: little bright bricks in four colours */
        static const u32 col[4] = {0xff60e0, 0x60f0ff, 0xffe040, 0x80ff80};
        MeshBuilder sb;
        if (!mb_begin(&sb, a, 1.0f)) break;
        mb_box(&sb, v3(-0.3f, -0.3f, -0.3f), v3(0.3f, 0.3f, 0.3f), col[k]);
        g_spark[k] = mb_finish(&sb, "sparkle");
    }
    mb_begin(&mb, a, 1.2f); /* shock ring */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 24; k++) {
        f32 a0 = 6.2831853f * k / 24, a1 = 6.2831853f * (k + 1) / 24;
        Vec3 p[4] = {v3(cosf(a0) * 0.8f, 0, sinf(a0) * 0.8f), v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(cosf(a1) * 0.8f, 0, sinf(a1) * 0.8f)};
        u32 cc[4] = {0x00ffc080, 0xc0fff0d0, 0xc0fff0d0, 0x00ffc080};
        f32 uv[8] = {0};
        mb_quad4(&mb, p, uv, cc);
    }
    g_ring = mb_finish(&mb, "ring");
    mb_begin(&mb, a, 1.2f); /* blue speed ring */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 24; k++) {
        f32 a0 = 6.2831853f * k / 24, a1 = 6.2831853f * (k + 1) / 24;
        Vec3 p[4] = {v3(cosf(a0) * 0.75f, 0, sinf(a0) * 0.75f), v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(cosf(a1) * 0.75f, 0, sinf(a1) * 0.75f)};
        u32 cc[4] = {0x203080ff, 0xe060a0ff, 0xe060a0ff, 0x203080ff};
        f32 uv[8] = {0};
        mb_quad4(&mb, p, uv, cc);
    }
    g_ring_blue = mb_finish(&mb, "speed ring");
    {
        Model *sr = model_load(a, root, "gamedata/common/shein1.brm");
        if (sr) {
            g_jring = tinted(a, sr, 0xff9030);
            g_jring_r = sr->h->radius > 0.01f ? sr->h->radius : 1.0f;
        }
    }
    combat_reset(c);
}

void combat_reset(Combat *c) {
    memset(c, 0, sizeof *c);
    c->hp = HERO_HP;
    c->car_hp = CAR_HP;
    c->mini_wait = 150.0f; /* the first little money safe after a few minutes */
}

void combat_kick(Combat *c, f32 shake, f32 rumble, f32 secs) {
    c->shake = MIN(1.6f, MAX(c->shake, shake));
    if (rumble > c->rumble) { c->rumble = MIN(1.0f, rumble); c->rumble_t = secs; }
}

void combat_explode_big(Combat *c, Vec3 p, f32 size) {
    if (size >= 0.5f && c->fx_sc > 0) { /* a bang near him: the camera shakes, the pad rumbles (less further away) */
        f32 d = v3_len(v3_sub(p, c->fx_at)), r = 30.0f * size;
        if (d < r) combat_kick(c, 0.9f * size * (1.0f - d / r), MIN(1.0f, 0.5f * size) * (1.0f - d / r), 0.12f + 0.1f * size);
    }
    int i = 0;
    for (int k = 0; k < 6; k++) /* a free slot, else the oldest explosion */
        if (c->fx[k].t <= 0) { i = k; break; } else if (c->fx[k].t > c->fx[i].t) i = k;
    c->fx[i].p = p;
    c->fx[i].t = 0.001f;
    c->fx[i].s = size;
}
void combat_explode(Combat *c, Vec3 p) { combat_explode_big(c, p, 1.0f); }
void combat_magic_size(Combat *c, Vec3 p, f32 size) {
    int i = 0;
    for (int k = 0; k < 6; k++) if (c->magic[k].t <= 0) { i = k; break; } else if (c->magic[k].t > c->magic[i].t) i = k;
    c->magic[i].p = p;
    c->magic[i].t = 0.001f;
    c->magic[i].s = size;
}
void combat_magic(Combat *c, Vec3 p) { combat_magic_size(c, p, 1.0f); }
#define HAZE_T 1.7f
void combat_gunsmoke(Combat *c, Vec3 p, Vec3 dir) {
    for (int n = 0; n < 2; n++) { /* a cloud that shoots out of the barrel and a slower one at its mouth */
        int i = 0;
        for (int k = 0; k < 8; k++) if (c->haze[k].t <= 0) { i = k; break; } else if (c->haze[k].t > c->haze[i].t) i = k;
        c->haze[i].p = p, c->haze[i].v = v3_scale(dir, n ? 3.0f : 9.0f), c->haze[i].t = 0.001f, c->haze[i].s = n ? 0.75f : 1.0f;
    }
}

static void draw_scaled(const Model *m, Vec3 p, f32 sx, f32 sy, f32 sz);
void combat_flames(Vec3 p, f32 time) { /* flickering flames and a column of smoke (a burning car) */
    if (!g_fire || !g_smoke) return;
    for (int k = 0; k < 3; k++) {
        f32 fl = 1.0f + 0.3f * sinf(time * 17.0f + k * 2.1f), s = (2.2f - k * 0.5f) * fl;
        draw_scaled(g_fire, v3(p.x + (k - 1) * 1.2f, p.y + 3.0f + k * 1.2f, p.z + sinf(time * 5.0f + k) * 0.6f), s, s * 1.4f, s);
    }
    f32 rise = fmodf(time * 1.5f, 1.0f);
    draw_scaled(g_smoke, v3(p.x, p.y + 7.0f + rise * 6.0f, p.z), 2.4f + rise * 2.0f, 2.0f, 2.4f + rise * 2.0f);
}

void combat_fireball(Vec3 p, f32 s) { if (g_fire) draw_scaled(g_fire, p, s, s * 1.3f, s); } /* 17-12: one flame (Basil-Brine's fire ring) */

void combat_exhaust(Vec3 p, Vec3 back, f32 k, f32 time) { /* round 69: the nitro's flames out of the back (k 0..1 = how hard) */
    if (!g_fire || k <= 0.02f) return;
    for (int j = 0; j < 4; j++) {
        f32 fl = 0.75f + 0.35f * sinf(time * 31.0f + j * 1.7f), d = (0.8f + j * 1.3f) * (0.5f + 0.7f * k), s = (1.1f - j * 0.2f) * fl * (0.5f + 0.6f * k);
        draw_scaled(g_fire, v3_add(p, v3_scale(back, d)), s, s * 0.8f, s);
    }
    atmos_oglow(v3_add(p, v3_scale(back, 1.5f)), 3.0f + 2.5f * k, 0.6f * k, 160.0f);
}

void combat_wreck(Combat *c, Vec3 p, f32 yaw, int vis) {
    int i = 0;
    for (int k = 1; k < 8; k++) /* reuse the oldest */
        if (c->wreck[k].t < c->wreck[i].t) i = k;
    c->wreck[i].p = p;
    c->wreck[i].yaw = yaw;
    c->wreck[i].vis = vis;
    c->wreck[i].t = 90.0f;
}

static void draw_scaled(const Model *m, Vec3 p, f32 sx, f32 sy, f32 sz) {
    Mat4 mm = {{sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, p.x, p.y, p.z, 1}};
    r_draw_model(m, &mm);
}

static void draw_fx(Combat *c) {
    for (int i = 0; i < 6; i++) {
        f32 t = c->fx[i].t;
        if (t <= 0 || !g_fire) continue;
        Vec3 p = c->fx[i].p;
        f32 S = c->fx[i].s > 0 ? c->fx[i].s : 1.0f; /* size */
        if (t < 0.9f) { /* shock wave along the ground */
            f32 r = (4.0f + 40.0f * t / 0.9f) * S;
            draw_scaled(g_ring, v3(p.x, p.y + 0.8f, p.z), r, 1, r);
        }
        /* the fireball swells, then rises and turns into the mushroom's cap */
        f32 grow = MIN(1.0f, t / 0.3f), fade = t > 2.6f ? MAX(0.0f, 1.0f - (t - 2.6f) / 1.2f) : 1.0f;
        f32 rise = (6.0f + 26.0f * MIN(1.0f, t / 1.6f)) * S;
        f32 fr = 13.0f * S * grow * (t < 1.2f ? 1.0f : MAX(0.0f, 1.0f - (t - 1.2f) / 1.0f));
        if (fr > 0.1f) draw_scaled(g_fire, v3(p.x, p.y + rise * 0.8f, p.z), fr, fr * 0.9f, fr);
        if (t > 0.25f && fade > 0.02f) {
            f32 cap = (7.0f + 14.0f * MIN(1.0f, (t - 0.25f) / 1.2f)) * fade * S;
            draw_scaled(g_smoke, v3(p.x, p.y + rise + 3.0f, p.z), cap, cap * 0.55f, cap);                   /* cap */
            draw_scaled(g_smoke, v3(p.x, p.y + rise * 0.5f + 1.0f, p.z), 3.6f * fade * S, rise * 0.55f, 3.6f * fade * S); /* stem */
            draw_scaled(g_smoke, v3(p.x, p.y + 1.5f, p.z), cap * 0.8f, 2.0f * fade, cap * 0.8f);            /* dust skirt */
        }
    }
    for (int i = 0; i < 6; i++) { /* magic: a soft white puff swelling and fading, sparkles spiralling up round him;
                                   * big (the musket made a pirate, round 41): a bigger puff, three times the sparkles in a whirl
                                   * that climbs higher, a ring of sparkles bursting outwards and a second puff popping */
        f32 t = c->magic[i].t, S = c->magic[i].s > 0 ? c->magic[i].s : 1.0f;
        if (t <= 0) continue;
        Vec3 p = c->magic[i].p;
        f32 life = 2.0f * MAX(1.0f, S * 0.65f), k = MIN(1.0f, t / 0.25f), fade = MAX(0.0f, 1.0f - t / (1.6f * MAX(1.0f, S * 0.6f)));
        f32 PS = MIN(S, 1.3f); /* (the puff: not bigger than that - it hid the new pirate) */
        if (g_puff && fade > 0) draw_scaled(g_puff, v3(p.x, p.y + 0.5f + t, p.z), 3.6f * PS * k * fade, 3.0f * PS * k * fade, 3.6f * PS * k * fade);
        if (g_puff && S > 1.5f && t > 0.35f && t < 1.4f) { /* the second pop */
            f32 k2 = MIN(1.0f, (t - 0.35f) / 0.2f), f2 = 1.0f - (t - 0.35f) / 1.05f;
            draw_scaled(g_puff, v3(p.x, p.y + 5.0f + t * 3.0f, p.z), 2.0f * k2 * f2, 1.7f * k2 * f2, 2.0f * k2 * f2);
        }
        int ns = S > 1.5f ? 36 : 12;
        f32 shrink = MAX(0.0f, 1.0f - t / life);
        for (int s = 0; s < ns && t < life; s++) { /* the whirl */
            f32 an = s * (6.2831853f / ns) * 3.0f + t * (5.0f + S), r = (1.5f + t * 2.0f) * (S > 1.5f ? 1.2f : 1.0f), h = (s % 6) * 0.7f + t * (S > 1.5f ? 5.0f : 4.0f);
            const Model *m = g_spark[s & 3];
            f32 sz = (S > 1.5f ? 2.6f : 1.3f) * shrink * (0.7f + 0.3f * sinf(t * 20.0f + s)); /* (big: twice the size, twinkling) */
            if (m) draw_scaled(m, v3(p.x + cosf(an) * r, p.y + h - 1.0f, p.z + sinf(an) * r), sz, sz, sz);
        }
        if (S > 1.5f && t < 1.0f) /* the ring bursting outwards */
            for (int s = 0; s < 16; s++) {
                f32 an = s * 0.3927f, r = t * 16.0f * S * 0.5f, sc = 3.0f * (1.0f - t);
                const Model *m = g_spark[(s + 1) & 3];
                if (m) draw_scaled(m, v3(p.x + cosf(an) * r, p.y + 0.5f + sinf(t * 9.0f + s) * 0.6f, p.z + sinf(an) * r), sc, sc, sc);
            }
    }
    int pow_on = 0; /* 19-12 (3): the POW much more see-through (alpha ~1/3, no depth writes - nothing hides behind it) */
    for (int i = 0; i < 4; i++) { /* the big-arm punch: a quick see-through fireball + white flash, a ring and sparks flying out */
        f32 t = c->pow[i].t, S = c->pow[i].s;
        if (t <= 0) continue;
        if (!pow_on) pow_on = 1, r_model_alpha(85), r_depth_write(0);
        Vec3 p = c->pow[i].p;
        f32 k = MIN(1.0f, t / 0.08f), fade = MAX(0.0f, 1.0f - t / 0.5f), r = (1.2f + 2.6f * k) * S * fade;
        if (g_puff && t < 0.15f) draw_scaled(g_puff, p, r * 0.7f, r * 0.7f, r * 0.7f);
        if (g_fire && r > 0.05f) draw_scaled(g_fire, p, r, r, r);
        if (g_ring) draw_scaled(g_ring, v3(p.x, p.y - 1.0f, p.z), (1.0f + 14.0f * t) * S, 1, (1.0f + 14.0f * t) * S);
        for (int s = 0; s < 10; s++) {
            f32 an = s * 0.628f + i, d = (1.0f + 18.0f * t) * S, sz = 1.2f * S * fade;
            if (g_spark[s & 3]) draw_scaled(g_spark[s & 3], v3(p.x + cosf(an) * d, p.y + sinf(s * 1.7f) * d * 0.5f, p.z + sinf(an) * d), sz, sz, sz);
        }
    }
    if (pow_on) r_model_alpha(255), r_depth_write(1);
    int haze_on = 0;
    for (int i = 0; i < 8; i++) { /* a big gun's smoke: very see-through, drifting on, swelling and thinning out; a flash first */
        f32 t = c->haze[i].t, S = c->haze[i].s;
        if (t <= 0) continue;
        f32 k = t / HAZE_T, r = (1.0f + 3.2f * sqrtf(k)) * S, go = 1.0f - expf(-3.0f * t);
        Vec3 p = v3_add(c->haze[i].p, v3(c->haze[i].v.x * go * 0.6f, c->haze[i].v.y * go * 0.6f + 1.8f * t, c->haze[i].v.z * go * 0.6f));
        if (!haze_on) haze_on = 1, r_depth_write(0);
        if (S >= 1.0f && t < 0.09f && g_fire) r_model_alpha(130), draw_scaled(g_fire, c->haze[i].p, 1.1f, 0.9f, 1.1f);
        r_model_alpha((int)(46.0f * (1.0f - k) + 1.0f));
        if (g_puff) draw_scaled(g_puff, p, r, r * 0.8f, r);
    }
    if (haze_on) r_model_alpha(255), r_depth_write(1);
    for (int i = 0; i < 8; i++) { /* burnt-out cars: flat black, no wheels, sitting on the ground */
        if (c->wreck[i].t <= 0) continue;
        CarVis *cv = carvis_get(c->wreck[i].vis);
        if (!cv || !cv->burnt) continue;
        f32 cy = cosf(c->wreck[i].yaw), sy = sinf(c->wreck[i].yaw);
        Vec3 f = v3(cy, 0, -sy), s = v3_cross(f, v3(0, 1, 0)), p = c->wreck[i].p;
        Mat4 m = {{f.x, f.y, f.z, 0, 0, 1, 0, 0, s.x, s.y, s.z, 0, p.x, p.y + cv->lift - cv->radius * 0.8f, p.z, 1}};
        if (cv->has_pre) { Mat4 bm = m4_mul(&m, &cv->pre); r_draw_model(cv->burnt, &bm); } /* (the ice buggy: turned into place first) */
        else r_draw_model(cv->burnt, &m);
    }
}

static void message(Combat *c, const char *s) {
    snprintf(c->msg, sizeof c->msg, "%s", s);
    c->msg_t = 2.5f;
}

void combat_molotov(Combat *c, Vec3 from, Vec3 to) {
    int k = 0;
    for (int q = 1; q < 6; q++) if (c->molo[q].t < c->molo[k].t) k = q;
    f32 dx = to.x - from.x, dz = to.z - from.z, T = CLAMP(sqrtf(dx * dx + dz * dz) / 11.0f, 1.1f, 2.0f), G = 30.0f; /* round 67: a high lob (apex ~G T^2 / 8 = 5-15 up) */
    c->molo[k].p = from;
    c->molo[k].v = v3(dx / T, (to.y - from.y + 0.5f * G * T * T) / T, dz / T);
    c->molo[k].t = 4.0f;
}
static void any_flame(Combat *c, Vec3 a, Vec3 b, f32 w) {
    int q = 0;
    for (int k = 1; k < 8; k++) if (c->nf_t[k] < c->nf_t[q]) q = k;
    c->nf_a[q] = a, c->nf_b[q] = b, c->nf_t[q] = 0.6f, c->nf_w[q] = w;
}
void combat_npc_flame(Combat *c, Vec3 a, Vec3 b) { any_flame(c, a, b, 1.0f); }
void combat_thin_flame(Combat *c, Vec3 a, Vec3 b) { any_flame(c, a, b, 0.42f); }

void combat_tracer(Combat *c, Vec3 a, Vec3 b) {
    int i = c->ntr < MAX_TRACERS ? c->ntr++ : 0;
    c->tr[i].a = a;
    c->tr[i].b = b;
    c->tr[i].t = 0.07f;
    c->tr[i].arrow = 0;
}

void combat_laser(Combat *c, Vec3 a, Vec3 b) {
    int i = c->ntr < MAX_TRACERS ? c->ntr++ : 0;
    c->tr[i].a = a;
    c->tr[i].b = b;
    c->tr[i].t = 0.16f;
    c->tr[i].arrow = 2; /* 2: a laser beam */
}

void combat_arrow(Combat *c, Vec3 a, Vec3 b) {
    int i = c->ntr < MAX_TRACERS ? c->ntr++ : 0;
    c->tr[i].a = a;
    c->tr[i].b = b;
    c->tr[i].t = ARROW_TIME;
    c->tr[i].arrow = 1;
}

static int oldest_pick(const Combat *c) {
    int o = 0;
    for (int i = 1; i < c->npick; i++)
        if (c->pick[i].life < c->pick[o].life) o = i;
    return o;
}

#define ONE_IS_ENOUGH(w) ((w) == WPN_KNIFE || (w) == WPN_SAW)
void combat_drop_weapon(Combat *c, Vec3 p, int wpn, int ammo) {
    if (ONE_IS_ENOUGH(wpn) && c->amm[wpn] > 0) return; /* (he has it) */
    int i = c->npick < MAX_PICKUPS ? c->npick++ : oldest_pick(c);
    c->pick[i].pos = p;
    c->pick[i].ammo = ammo;
    c->pick[i].gold = 0;
    c->pick[i].wpn = wpn;
    c->pick[i].life = 150.0f;
}

void combat_drop(Combat *c, Vec3 p, int ammo) {
    combat_drop_weapon(c, p, WPN_PISTOL, ammo);
}

void combat_drop_gold(Combat *c, Vec3 p, int coins) {
    int i = c->npick < MAX_PICKUPS ? c->npick++ : oldest_pick(c);
    c->pick[i].pos = p;
    c->pick[i].ammo = 0;
    c->pick[i].wpn = 0;
    c->pick[i].gold = coins;
    c->pick[i].life = 120.0f;
    c->pick[i].lat = v3(1e6f, 0, 0), c->pick[i].lift = 0;
}

/* the weapons: name (switching), HUD (%d = shots), picked-up message, rank (a better one picked up goes into his
 * hand: fist < sword < bow < pistol < laser < minigun < bazooka < the special guns), time between shots, hold to fire */
typedef struct { const char *name, *hud, *picked; int rank; f32 cool; int hold; } WeaponDef;
static const WeaponDef k_wpn[WPN_COUNT] = {
    [WPN_FIST] = {"[FIST] FIST", "[FIST] FIST", "", 0, 0.38f, 0},
    [WPN_KNIFE] = {"[SWORD] SWORD", "[SWORD] SWORD", "[SWORD][OK] SWORD PICKED UP", 1, 0.38f, 0},
    [WPN_BOW] = {"[BOW] BOW AND ARROW", "[BOW] BOW  %d ARROWS", "[BOW][OK] BOW AND ARROW PICKED UP", 2, 0.75f, 0},
    [WPN_PISTOL] = {"[PISTOL] PISTOL", "[PISTOL] PISTOL  %d", "[PISTOL][OK] PISTOL PICKED UP", 3, 0.33f, 0},
    [WPN_LASER] = {"[LASER] LASER CANNON", "[LASER] LASER  %d", "[LASER][OK] LASER CANNON PICKED UP", 4, 0.33f, 0},
    [WPN_MINIGUN] = {"[MINIGUN] MINIGUN", "[MINIGUN] MINIGUN  %d", "[MINIGUN][OK] MINIGUN", 5, 0.094f, 1}, /* (19-12: 20 % slower - 0.075) */
    [WPN_BAZOOKA] = {"[BAZOOKA] BAZOOKA", "[BAZOOKA] BAZOOKA  %d", "[BAZOOKA][OK] BAZOOKA", 6, 1.3f, 0},
    [WPN_MUSKET] = {"[MUSKET] PIRATE MUSKET", "[MUSKET] PIRATE MUSKET  %d", "[MUSKET][PIRATE] PIRATE MUSKET! SHOOT - THEY TURN INTO PIRATES", 7, 1.0f, 0},
    [WPN_SLIME] = {"[SLIME] SLIME GUN", "[SLIME] SLIME  %d", "[SLIME][OK] SLIME GUN", 7, 0.6f, 0},
    [WPN_FREEZE] = {"[ICE] FREEZE GUN", "[ICE] FREEZE  %d", "[ICE][OK] FREEZE GUN", 7, 0.5f, 0},
    [WPN_FLAME] = {"[FIRE] FLAMETHROWER", "[FIRE] FLAMES  %d", "[FIRE][OK] FLAMETHROWER! HOLD FIRE DOWN", 8, 0.2f, 1}, /* (hold: 5 a second) */
    [WPN_PICK] = {"[BUILD] PICKAXE", "[BUILD] PICKAXE", "", 1, 0.3f, 0}, /* 21-12: the mine's (a few quick blows: a block gone) */
    [WPN_SAW] = {"[SAW] CHAINSAW", "[SAW] CHAINSAW", "[SAW][OK] ICE PLANET CHAINSAW!", 2, 0.42f, 0}, /* (round 55h: melee, long reach, one cut kills) */
};
#define PISTOL_SHOTS 4 /* per pistol / box picked up (4 until round 41, then 2, round 55f: 4 again) */
#define SLIME_SHOTS 14 /* the slime pistol: found, dropped or bought */
#define FLAME_AMMO 25 /* the flamethrower: 5 used a second while the fire comes out (5 s of fire; round 52: 50 -> 25) */
static const short k_wpn_buy[WPN_COUNT] = {[WPN_PISTOL] = 15, [WPN_BOW] = 25, [WPN_MINIGUN] = 50, [WPN_KNIFE] = 1, [WPN_BAZOOKA] = 20, /* bought: so many shots */
                                           [WPN_LASER] = 15, [WPN_MUSKET] = 8, [WPN_SLIME] = SLIME_SHOTS, [WPN_FREEZE] = 20, [WPN_FLAME] = 50, [WPN_SAW] = 1};
static const short k_wpn_drop[WPN_COUNT] = {[WPN_PISTOL] = PISTOL_SHOTS, [WPN_BOW] = 8, [WPN_MINIGUN] = 50, [WPN_KNIFE] = 1, [WPN_BAZOOKA] = 10, /* dropped by somebody who bought it */
                                           [WPN_LASER] = 20, [WPN_MUSKET] = 3, [WPN_SLIME] = SLIME_SHOTS, [WPN_FREEZE] = 10, [WPN_FLAME] = FLAME_AMMO, [WPN_SAW] = 1};
void combat_drop_bought(Combat *c, Vec3 p, int armed) { /* somebody's shop-bought gun (Ped.armed), with the shots of k_wpn_drop */
    static const u8 of[12] = {0, WPN_PISTOL, WPN_BOW, WPN_KNIFE, WPN_LASER, WPN_MINIGUN, WPN_SAW, WPN_BAZOOKA, WPN_FLAME, WPN_MUSKET, WPN_SLIME, WPN_FREEZE};
    if (armed < 1 || armed > 11) return;
    combat_drop_weapon(c, p, of[armed], k_wpn_drop[of[armed]]);
    if (TESTENV("BRW_LOGSHOP")) LOG("shopping: dropped %s + %d", k_wpn[of[armed]].name, k_wpn_drop[of[armed]]);
}

/* melee weapons: the fist, the sword, the chainsaw - how far they reach */
#define IS_MELEE(w) ((w) == WPN_FIST || (w) == WPN_KNIFE || (w) == WPN_SAW || (w) == WPN_PICK)
static f32 melee_reach(int w) { return w == WPN_SAW ? PUNCH_RANGE * 2.6f : w == WPN_KNIFE || w == WPN_PICK ? PUNCH_RANGE * 1.7f : PUNCH_RANGE; }
#define HAVE(c, w) ((w) == WPN_FIST || (c)->amm[w] > 0)
#define SLIME_R 13.5f /* a puddle's radius (3 x 4.5 since round 39) */
#define FLAME_RANGE 24.0f
/* World.wspot kinds: what lies there, how many shots, back after (game seconds), straight into the hand */
typedef struct { int weapon, ammo; f32 back; int take; } WSpotDef;
static const WSpotDef k_wspot[WSPOT_COUNT] = {
    [WSPOT_MUSKET] = {WPN_MUSKET, 3, 600.0f, 1}, /* the pirate musket on the hideout (5 shots until round 31) */
    [WSPOT_PISTOL] = {WPN_PISTOL, PISTOL_SHOTS, 180.0f, 0}, /* a pistol on the hideout's end block */
    [WSPOT_SLIME] = {WPN_SLIME, SLIME_SHOTS, 300.0f, 1},  /* the slime pistol on top of the pyramid */
    [WSPOT_FREEZE] = {WPN_FREEZE, 10, 300.0f, 1}, /* the freeze pistol on the Ice Planet (round 54; before the Sabre tower) */
    [WSPOT_FLAME] = {WPN_FLAME, FLAME_AMMO, 300.0f, 1}, /* the flamethrower on the stones in the volcano's lava lake */
    [WSPOT_SAW] = {WPN_SAW, 1, 120.0f, 1}, /* round 57: the Ice Planet chainsaw, in the dome's weapon corner */
    [WSPOT_PISTOL5] = {WPN_PISTOL, PISTOL_SHOTS, 300.0f, 0}, /* round 69: pistols on the high platforms (admiral pole, volcano perch) */
    [WSPOT_BOW] = {WPN_BOW, 8, 300.0f, 0}, /* round 69: Robin Hood's free bows up on his platform (back after 5 minutes) */
};

#define COIN_MAGNET 22.0f /* coins this close (on foot) glide to Redbeard (20-12: 11 -> 22, twice the reach) */
/* what the sellers have: IT_*, or IT_GUN + a line of the gun shops' list */
enum { IT_HEALTH = 2, IT_CLOSE = 4, IT_GUN = 200 };
static const struct { u8 wpn, price; } k_wares[NGUN_WARES] = GUN_WARES;
#define ALL_GUNS IT_GUN, IT_GUN + 1, IT_GUN + 2, IT_GUN + 3, IT_GUN + 4, IT_GUN + 5, IT_GUN + 6, IT_GUN + 7, IT_GUN + 8, IT_GUN + 9
static const int k_menu[13][13] = {{ALL_GUNS, IT_HEALTH, IT_CLOSE, -1}, {ALL_GUNS, IT_HEALTH, IT_CLOSE, -1}, {5, 18, 4, -1}, {ALL_GUNS, IT_HEALTH, IT_CLOSE, -1}, {8, 9, 20, 4, -1},
                                 {4, -1}, {19, 4, -1}, {4, -1}, {4, -1}, {4, -1}, {21, 4, -1}, {4, -1}, {22, 4, -1}}; /* 12: the wind shop (the tornado) */ /* 11: the number plate shop (16-12: the keyboard opens instead) */ /* 10: the clockmaker (round 73: slow time) */ /* 7: the barracks - the designer opens instead (a row here so a stray frame can't read past the table: it crashed); 6: the Ice Planet dome (round 58g);  3: the blacksmith, 4: Octan, 5: the painter (6 colours) */
#define IT_PAINT 100 /* the painter's lines: IT_PAINT + a car paint (carvis.h) */
#define IS_PAINT(it) ((it) > IT_PAINT && (it) < IT_PAINT + CAR_PAINTS && (it) < IT_GUN)
#define SHOP_ROWS 9  /* lines of a long menu shown at a time (it scrolls) */
static const char *k_paint_name[CAR_PAINTS - 1] = {"GREEN", "RED", "BLUE", "YELLOW", "BLACK", "WHITE", "PINK", "ORANGE", "PURPLE", "TURQUOISE", "LIME", "LIGHT BLUE", "BROWN"};
const char *combat_paint_name(int paint) { return paint >= 1 && paint < CAR_PAINTS ? lang_tr(k_paint_name[paint - 1]) : "?"; }
#define MENU_KIND(c) ((unsigned)(c)->shop_kind < sizeof k_menu / sizeof k_menu[0] ? (c)->shop_kind : 0)
#define HEALTH_PRICE 1
#define SKIP_ITEM(c, it) ((it) == IT_HEALTH && (c)->hp >= combat_max_hp(c) - 0.01f) /* (full health is only for sale to someone who is hurt) */
static int shop_n(const Combat *c) {
    int n = 0;
    if (MENU_KIND(c) == 5) return CAR_PAINTS;
    for (const int *m = k_menu[MENU_KIND(c)]; *m >= 0; m++) n += !SKIP_ITEM(c, *m);
    return n;
}
static int shop_item(const Combat *c, int sel) {
    sel %= shop_n(c);
    if (MENU_KIND(c) == 5) return sel < CAR_PAINTS - 1 ? IT_PAINT + 1 + sel : IT_CLOSE; /* (every paint, then CLOSE) */
    const int *m = k_menu[MENU_KIND(c)];
    for (;; m++) if (!SKIP_ITEM(c, *m) && sel-- == 0) return *m;
}
static const char *item_name(int it) {
    if (IS_PAINT(it)) { /* the painter: "PAINT THE CAR RED" */
        static char t[96];
        snprintf(t, sizeof t, T("PAINT THE CAR %s"), combat_paint_name(it - IT_PAINT));
        return t;
    }
    if (it >= IT_GUN) { /* "PISTOL + 4" (without the name's picture: shop_icon draws it) */
        static char t[96];
        int wp = k_wares[it - IT_GUN].wpn;
        const char *n = lang_tr(k_wpn[wp].name), *e = strchr(n, ']');
        n = e ? e + 1 : n;
        while (*n == ' ') n++;
        if (k_wpn_buy[wp] > 1) snprintf(t, sizeof t, "%s + %d", n, k_wpn_buy[wp]);
        else snprintf(t, sizeof t, "%s", n);
        return t;
    }
    return it == 22 ? "TORNADO (POWER-UP)" : it == 21 ? "SLOW TIME (POWER-UP)" : it == 19 ? "ICE PLANET SOLDIER" : it == 18 ? "ULTRA SOLDIER WITH MINIGUN" : it == 5 ? "PIRATE SOLDIER" : it == 20 ? "NITRO TURBO FOR THE CAR"
         : it == 8 ? "CAR -> HELICOPTER" : it == 9 ? "HELICOPTER -> CAR  FREE" : it == IT_HEALTH ? "FULL HEALTH" : "CLOSE";
}
static int item_price(const Combat *c, int it) {
    return it >= IT_GUN ? k_wares[it - IT_GUN].price : it == 22 ? TORNADO_PRICE : it == 21 ? SLOW_PRICE : it == 20 ? NITRO_PRICE : it == 19 || it == 5 ? 10 : it == 18 ? ULTRA_PRICE : IS_PAINT(it) ? PAINT_PRICE
         : it == 8 ? (c->heli_paid ? 0 : HELI_PRICE) : it == IT_HEALTH ? HEALTH_PRICE : 0;
}

/* the picture in front of each shop line (icons.h) */
static void shop_icon(int it, f32 x, f32 y, f32 sc) {
    static const char *nm[12] = {"PISTOL", "AMMO", "HEART", "MINIGUN", "BACK", "PIRATE", "BAZOOKA", "BAZOOKA", "HELI", "HELI", "SLIME", "ICE"};
    if (it >= IT_GUN) {
        const char *n = k_wpn[k_wares[it - IT_GUN].wpn].name, *e = strchr(n, ']');
        if (e) icon_draw(icon_find(n + 1, (int)(e - n - 1)), x, y, sc * 1.1f);
    } else if (it >= 0 && it < 12) icon_draw(icon_find(nm[it], (int)strlen(nm[it])), x, y, sc * 1.1f);
    else if (it == 19) icon_draw(icon_find("SAW", 3), x, y, sc * 1.1f);
    else if (it == 22) icon_draw(icon_find("TORNADO", 7), x, y, sc * 1.1f);
    else if (it == 21) icon_draw(icon_find("CLOCK", 5), x, y, sc * 1.1f);
    else if (it == 20) { icon_draw(icon_find("CAR", 3), x, y, sc * 1.1f); icon_draw(icon_find("FIRE", 4), x - 9 * sc, y, sc * 0.9f); }
    else if (it == 18) icon_draw(icon_find("PIRATE", 6), x - sc * 1.0f, y - sc * 2.5f, sc * 1.4f); /* (the ultra soldier: a big pirate) */
    else if (IS_PAINT(it)) { /* a swatch of the colour */
        r_quad2d(x, y, 10 * sc * 1.1f, 10 * sc * 1.1f, 0, 0, 0, 0, 0, 0x101010ff);
        r_quad2d(x + sc, y + sc, 8 * sc * 1.1f, 8 * sc * 1.1f, 0, 0, 0, 0, 0, k_car_paint[it - IT_PAINT] << 8 | 0xff);
    }
}

static int buy_weapon(Combat *c, int wpn, int price) { /* the gun shops and the sellers */
    if ((wpn == WPN_KNIFE || wpn == WPN_SAW) && c->amm[wpn] > 0) { /* (one is enough) */
        c->weapon = wpn;
        message(c, "[OK] YOU ALREADY HAVE IT");
        return 0;
    }
    if (c->gold < price) {
        message(c, "[GOLD][X] NOT ENOUGH GOLD");
        return 0;
    }
    c->gold -= price;
    c->amm[wpn] += k_wpn_buy[wpn];
    c->weapon = wpn;
    message(c, k_wpn[wpn].picked);
    return 1;
}

int combat_shop(Combat *c, int up, int down, int buy) {
    if (!c->shop_open) return 0;
    int n = shop_n(c);
    if (up) c->shop_sel = (c->shop_sel + n - 1) % n;
    if (down) c->shop_sel = (c->shop_sel + 1) % n;
    if (!buy) return 0;
    int s = shop_item(c, c->shop_sel);
    if (s == IT_CLOSE) {
        c->shop_open = 0;
        return 0;
    }
    if (s == 8 || s == 9) return s == 8 ? 3 : 4; /* the helicopter: the game checks the car and takes the gold */
    if (s == 20) return 7; /* round 69: nitro - the game finds the parked car and takes the gold */
    if (IS_PAINT(s)) return 10 + s - IT_PAINT; /* the paint: the game finds the car in the garage and takes the gold */
    if (s == 21 && c->pu_have[PU_SLOW]) { /* round 73: slow time - one is enough */
        c->power = PU_SLOW;
        message(c, "[CLOCK][OK] YOU ALREADY HAVE IT");
        return 0;
    }
    if (s == 22 && c->pu_have[PU_TORNADO]) {
        c->power = PU_TORNADO;
        message(c, "[TORNADO][OK] YOU ALREADY HAVE IT");
        return 0;
    }
    if (s >= IT_GUN) return buy_weapon(c, k_wares[s - IT_GUN].wpn, k_wares[s - IT_GUN].price);
    if (c->gold < item_price(c, s)) {
        message(c, "[GOLD][X] NOT ENOUGH GOLD");
        return 0;
    }
    c->gold -= item_price(c, s);
    if (s == 21) {
        c->pu_have[PU_SLOW] = 1;
        c->power = PU_SLOW;
        message(c, "[CLOCK][OK] SLOW TIME! EVERYTHING ELSE GOES SLOW");
        return 1;
    }
    if (s == 22) {
        c->pu_have[PU_TORNADO] = 1;
        c->power = PU_TORNADO;
        message(c, "[TORNADO][OK] TORNADO! IT BLOWS EVERYONE AWAY");
        return 1;
    }
    if (s == 5) return 2; /* a pirate soldier: the game hires him (and refunds if he has five) */
    if (s == 18) return 5;
    if (s == 19) return 6; /* round 58g: the Ice Planet soldier (refund if he already has one) */ /* the ultra soldier with a minigun: the game hires him (refund if he already has one) */
    c->hp = combat_max_hp(c); /* full health (with double health: the double bar) */
    message(c, "[OK] BOUGHT!");
    return 1;
}

void combat_damage(Combat *c, f32 dmg) {
    if (TESTENV("BRW_NOHURT")) return; /* test: nothing hurts him */
    if (c->dead_t > 0 || c->in_menu || c->safe_t > 0 || c->title) return;
    if (c->armor > 0) { /* 16-12: the armour takes the whole hit (even the one that breaks it) */
        c->armor -= dmg;
        c->armor_hurt_t = 0.3f;
        c->armor_hit = 1;
        combat_kick(c, 0.2f, 0.35f, 0.12f);
        if (c->armor <= 0) {
            c->armor = 0;
            c->armor_broke = 1;
            message(c, "[ARMOR][X] THE ARMOUR IS GONE!");
        }
        return;
    }
    c->hp -= dmg;
    c->hurt_t = 0.35f;
    combat_kick(c, 0.35f, 0.6f, 0.18f);
    if (c->hp <= 0) {
        c->hp = 0;
        c->dead_t = 3.5f;
        message(c, "[SKULL] YOU WERE DEFEATED!");
    }
}

static Vec3 fwd_of(const Actor *a) { return v3(cosf(a->yaw), 0, -sinf(a->yaw)); }
static Vec3 g_melee_f; /* the way this punch / sword swing goes (turned towards the nearest one in reach: round 44) */

/* 22-12: a weapon picked up goes into his hand only if he holds his fists or the pistol - never swapped away from
 * another weapon he chose (nor from trained fists, 19-12, or the mine's pickaxe, 21-12). Bought ones still go into the hand. */
static int auto_switch_ok(const Combat *c) {
    if (c->weapon == WPN_FIST) return gym_strength() <= 0.05f;
    return c->weapon == WPN_PISTOL;
}

int combat_update(Combat *c, const World *w, Actor *hero, int on_foot, int fire, int fire_held, int switch_wpn, Peds *ps, struct Traffic *tr, f32 dt) {
    int sfx = 0;
    for (int i = 0; i < 6; i++)
        if (c->fx[i].t > 0 && (c->fx[i].t += dt) > 4.0f) c->fx[i].t = 0;
    for (int i = 0; i < 4; i++)
        if (c->pow[i].t > 0 && (c->pow[i].t += dt) > 0.5f) c->pow[i].t = 0;
    for (int i = 0; i < 8; i++)
        if (c->haze[i].t > 0 && (c->haze[i].t += dt) > HAZE_T) c->haze[i].t = 0;
    for (int i = 0; i < (int)(sizeof c->magic / sizeof c->magic[0]); i++)
        if (c->magic[i].t > 0 && (c->magic[i].t += dt) > 2.0f * MAX(1.0f, c->magic[i].s * 0.65f)) c->magic[i].t = 0;
    for (int i = 0; i < 8; i++) c->wreck[i].t -= dt;
    chests_update(c, w, hero->pos, dt);
    c->car_hurt_t -= dt;
    c->cool -= dt;
    c->flame_t -= dt;
    for (int q = 0; q < 8; q++) c->nf_t[q] -= dt;
    c->msg_t -= dt;
    c->hurt_t -= dt;
    c->armor_hurt_t -= dt;
    if (c->safe_t > 0) c->safe_t -= dt;
    for (int q = 0; q < 6; q++) { /* round 66: molotovs - fly in an arc, break into a pool of fire */
        if (c->molo[q].t <= 0) continue;
        c->molo[q].t -= dt;
        c->molo[q].v.y -= 30.0f * dt;
        Vec3 np = v3_add(c->molo[q].p, v3_scale(c->molo[q].v, dt));
        GroundHit g;
        int land = world_ground(w, np.x, np.z, c->molo[q].p.y + 1.0f, &g) && np.y <= g.y + 0.2f;
        if (!land && c->molo[q].t > 0) { c->molo[q].p = np; continue; }
        c->molo[q].t = 0;
        int f = 0;
        for (int k = 1; k < 6; k++) if (c->mfire[k].t < c->mfire[f].t) f = k;
        c->mfire[f].p = land ? v3(np.x, g.y, np.z) : np;
        c->mfire[f].t = 4.0f;
        sfx |= CSFX_MOLO;
        f32 hd = v3_len(v3_sub(hero->pos, c->mfire[f].p));
        if (hd < 3.0f) { /* right at him: a splash of fire */
            if (on_foot) combat_damage(c, 3.0f);
            else c->car_hp -= 0.4f, c->car_hurt_t = 0.3f;
        }
    }
    for (int k = 0; k < 6; k++) { /* the pools of fire: burn whoever stands in them (not the activists) */
        if (c->mfire[k].t <= 0) continue;
        c->mfire[k].t -= dt;
        Vec3 fp = c->mfire[k].p;
        f32 dx = hero->pos.x - fp.x, dz = hero->pos.z - fp.z;
        if (dx * dx + dz * dz < 3.6f * 3.6f && fabsf(hero->pos.y - fp.y) < 3.0f && (c->mf_tick -= dt) <= 0) {
            c->mf_tick = 0.5f;
            if (on_foot) combat_damage(c, 2.0f);
            else c->car_hp -= 0.2f, c->car_hurt_t = 0.3f;
        }
        for (int i = 0; i < MAX_PEDS; i++) {
            Ped *pd = &ps->p[i];
            if (!pd->active || pd->state != PED_WALK || pd->demo || pd->bomber || pd->burning || peds_loyal(ps, i)) continue;
            f32 px = pd->a.pos.x - fp.x, pz = pd->a.pos.z - fp.z;
            if (px * px + pz * pz < 3.2f * 3.2f && fabsf(pd->a.pos.y - fp.y) < 3.0f) peds_ignite(ps, i);
        }
    }
    for (int q = 0; q < 4; q++) { /* slime blobs: fly in an arc, a puddle where they land */
        if (c->blob[q].t <= 0) continue;
        c->blob[q].t -= dt;
        c->blob[q].v.y -= 30.0f * dt;
        Vec3 np = v3_add(c->blob[q].p, v3_scale(c->blob[q].v, dt));
        GroundHit g;
        if (world_ground(w, np.x, np.z, c->blob[q].p.y + 1.0f, &g) && np.y <= g.y + 0.2f) {
            int s = 0;
            for (int k = 1; k < 8; k++) if (c->slime[k].t < c->slime[s].t) s = k; /* a free one (or the oldest) */
            c->slime[s].p = v3(np.x, g.y, np.z);
            c->slime[s].t = 25.0f;
            { /* a big puddle on the ground under it (round 41, with the world check's idea): the plane that fits the ground at
               * 5 x 5 points, the rim lifted over the highest of them (nothing pokes through; +0.5: roads are drawn 0.45 over
               * the ground) and the sides deep enough to reach under the lowest (no gap - before it floated) */
                f32 o = SLIME_R * 0.45f, hs[25], sx = 0, sz = 0, sxx = 0, szz = 0, mean = 0;
                for (int iz = 0; iz < 5; iz++)
                    for (int ix = 0; ix < 5; ix++) {
                        f32 dx = (ix - 2) * o, dz = (iz - 2) * o, h = g.y;
                        GroundHit q2;
                        if (world_ground(w, np.x + dx, np.z + dz, g.y + 8.0f, &q2) && q2.y > g.y - 8.0f) h = q2.y;
                        hs[iz * 5 + ix] = h;
                        mean += h;
                        sx += h * dx, sz += h * dz, sxx += dx * dx, szz += dz * dz;
                    }
                mean /= 25.0f;
                f32 gx = CLAMP(sx / sxx, -0.6f, 0.6f), gz = CLAMP(sz / szz, -0.6f, 0.6f), rmax = -1e9f, rmin = 1e9f;
                for (int iz = 0; iz < 5; iz++)
                    for (int ix = 0; ix < 5; ix++) {
                        f32 r = hs[iz * 5 + ix] - (mean + gx * (ix - 2) * o + gz * (iz - 2) * o);
                        rmax = MAX(rmax, r), rmin = MIN(rmin, r);
                    }
                c->slime[s].gx = gx;
                c->slime[s].gz = gz;
                c->slime[s].p.y = mean + MIN(rmax, 2.5f) + 0.5f;
                c->slime[s].depth = CLAMP(rmax - rmin + 1.2f, 1.2f, 5.0f);
            }
            c->blob[q].t = 0;
        } else {
            c->blob[q].p = np;
        }
    }
    for (int k = 0; k < 8; k++) { /* the puddles: people slip and fall over, cars spin round (and may blow up) */
        if (c->slime[k].t <= 0) continue;
        c->slime[k].t -= dt;
        Vec3 sp = c->slime[k].p;
        for (int i = 0; i < MAX_PEDS; i++) {
            Ped *pd = &ps->p[i];
            Vec3 d = v3_sub(pd->a.pos, sp);
            if (!pd->active || pd->state != PED_WALK || pd->frozen_t > 0 || peds_loyal(ps, i) || d.x * d.x + d.z * d.z > SLIME_R * SLIME_R || fabsf(d.y) > 4.0f) continue;
            peds_slime(ps, i); /* round 40: all green, screaming, running about - then dead */
        }
        for (int i = 0; tr && i < tr->n; i++) {
            TrafficCar *tc = &tr->cars[i];
            Vec3 d = v3_sub(tc->pos, sp);
            if (!tc->active || !tc->on_lane || tc->skid_t > 0 || tc->frozen_t > 0 || d.x * d.x + d.z * d.z > (SLIME_R + 1.5f) * (SLIME_R + 1.5f) || fabsf(d.y) > 3.0f) continue;
            /* lost control: slides on spinning whole turns, now this way, now that (traffic.c), and a knock to it */
            Vec3 f = tc->fwd;
            tc->skid_v = v3_scale(f, MAX(tc->speed, 14.0f));
            tc->skid_t = 3.0f; /* (then it blows up: traffic.c) */
            tc->skid_turn = 0.7f;
            tc->skid_spin = (i & 1 ? 7.0f : -7.0f);
            tc->bvel.y += 3.0f;
            tc->hp--, tc->hero_hit = 1;
        }
    }
    for (int k = 0; k < w->nwspot && k < 16; k++) { /* the weapons waiting at fixed spots */
        c->wspot_wait[k] -= dt;
        if (c->wspot_wait[k] > 0 || !on_foot) continue;
        Vec3 d = v3_sub(w->wspot[k].p, hero->pos);
        if (d.x * d.x + d.z * d.z > 3.0f * 3.0f || fabsf(d.y) > 3.5f) continue;
        const WSpotDef *s = &k_wspot[w->wspot[k].kind % WSPOT_COUNT];
        c->amm[s->weapon] += s->ammo;
        if (auto_switch_ok(c) && (s->take || k_wpn[c->weapon].rank < k_wpn[s->weapon].rank)) c->weapon = s->weapon;
        c->wspot_wait[k] = s->back;
        message(c, k_wpn[s->weapon].picked);
        sfx |= CSFX_PICKUP;
    }
    for (int i = 0; i < c->ntr; i++) c->tr[i].t -= dt;
    for (int i = 0; i < c->ntr; i++) /* drop finished tracers / arrows */
        if (c->tr[i].t <= 0) c->tr[i--] = c->tr[--c->ntr];
    for (int i = 0; i < c->npick; i++) /* weapons on the ground vanish after a while; a sword or a chainsaw he has already: at once */
        if ((c->pick[i].life -= dt) <= 0 || (ONE_IS_ENOUGH(c->pick[i].wpn) && c->amm[c->pick[i].wpn] > 0)) c->pick[i--] = c->pick[--c->npick];
    if (c->dead_t > 0) {
        c->dead_t -= dt;
        hero->aim = hero->punch = 0;
        return 0;
    }
    f32 maxhp = combat_max_hp(c);
    if (c->hp < maxhp) c->hp = MIN(maxhp, c->hp + (c->hurt_t < -8.0f ? 1.0f : 0.25f) * dt); /* heals slowly */
    { /* the car mends the same way (the same share of its health per second; a burning wreck (0) does not) */
        f32 cm1 = c->car_max > 0 ? c->car_max : CAR_HP, carmax = c->power == PU_METAL ? 2.0f * cm1 : cm1;
        if (c->car_hp > 0 && c->car_hp < carmax)
            c->car_hp = MIN(carmax, c->car_hp + (c->car_hurt_t < -8.0f ? 1.0f : 0.25f) * (cm1 / HERO_HP) * dt);
    }
    Vec3 at = on_foot ? hero->pos : c->car_at;
    f32 pr = on_foot ? 2.8f : 4.6f; /* the car sweeps things up too */
    mini_chests(c, w, at, dt);
    if (on_foot) /* coin magnet (on foot only): coins within COIN_MAGNET glide to him, faster the closer they get */
        for (int i = 0; i < c->npick; i++) {
            if (!c->pick[i].gold) continue;
            Vec3 d = v3_sub(v3_add(at, v3(0, 0.5f, 0)), c->pick[i].pos);
            f32 dl = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            if (dl > COIN_MAGNET || dl < 0.05f || fabsf(d.y) > 6.0f) continue;
            f32 step = MIN(dl, (8.0f + 30.0f * (1.0f - dl / COIN_MAGNET)) * dt);
            c->pick[i].pos = v3_add(c->pick[i].pos, v3_scale(d, step / dl));
        }
    for (int i = 0; i < c->npick; i++) { /* a big coin stands on the highest ground under its width (a slope, a kerb), also while it glides */
        Vec3 q = c->pick[i].pos;
        if (c->pick[i].gold < 3 || v3_dist2_xz(q, c->pick[i].lat) < 0.04f) continue;
        f32 r = COIN_R(c->pick[i].gold), top = q.y;
        for (int k = 0; k < 16; k++) { /* two rings: the edge and half way */
            GroundHit g;
            f32 a = 0.7853982f * (f32)k, l = k < 8 ? r : 0.5f * r;
            if (world_ground(w, q.x + cosf(a) * l, q.z + sinf(a) * l, q.y + r, &g)) top = MAX(top, g.y);
        }
        c->pick[i].lat = q, c->pick[i].lift = top - q.y;
        if (TESTENV("BRW_LOGCOIN")) LOG("coin: %d gold at %.1f %.1f %.1f, lifted %.1f", c->pick[i].gold, q.x, q.y, q.z, top - q.y);
    }
    for (int i = 0; i < c->npick; i++) { /* walk (or drive) over a pistol: pick it up */
        Vec3 d = v3_sub(c->pick[i].pos, at);
        if (d.x * d.x + d.z * d.z >= pr * pr || fabsf(d.y) >= 3.5f) continue;
        if (c->pick[i].gold) {
            c->gold += c->pick[i].gold;
            char m[160];
            snprintf(m, sizeof m, T("[GOLD] +%d GOLD"), c->pick[i].gold);
            message(c, m);
            c->pick[i--] = c->pick[--c->npick];
            sfx |= CSFX_COIN;
            continue;
        }
        int got = c->pick[i].wpn > WPN_FIST && c->pick[i].wpn < WPN_COUNT ? c->pick[i].wpn : WPN_PISTOL;
        c->amm[got] = (got == WPN_KNIFE || got == WPN_SAW) ? 1 : c->amm[got] + c->pick[i].ammo;
        message(c, k_wpn[got].picked);
        if (k_wpn[got].rank > k_wpn[c->weapon].rank && auto_switch_ok(c)) c->weapon = got; /* a better weapon than the one in his hand */
        c->pick[i--] = c->pick[--c->npick];
        sfx |= CSFX_PICKUP;
    }
    if (!on_foot) {
        hero->aim = hero->punch = hero->hold2 = 0;
        return sfx;
    }
    if (!HAVE(c, c->weapon)) c->weapon = WPN_FIST;
    hero->hold2 = c->weapon == WPN_SAW ? 1.0f : 0.0f; /* round 55h: both hands on the chainsaw */
    if (switch_wpn) { /* Tab: the next weapon he has */
        int wpn = c->weapon, step = switch_wpn < 0 ? WPN_COUNT - 1 : 1;
        do wpn = (wpn + step) % WPN_COUNT;
        while (!HAVE(c, wpn));
        if (wpn == c->weapon) message(c, "[FIST] ONLY FISTS - PICK UP A WEAPON");
        else message(c, k_wpn[wpn].name);
        c->weapon = wpn;
    }
    /* punch: the arm shoots out and back */
    if (c->punch_t > 0) {
        c->punch_t -= dt;
        f32 t = 1.0f - c->punch_t / 0.32f;
        hero->punch = t < 0.35f ? t / 0.35f : MAX(0.0f, 1.0f - (t - 0.35f) / 0.65f);
        if (t > 0.3f && !c->punched) { /* the moment of impact */
            c->punched = 1;
            Vec3 f = g_melee_f;
            if (c->weapon == WPN_PICK || c->weapon == WPN_SAW) c->mine_hit = 1, c->mine_f = f; /* (21-12: mine.c - the block in front; the chainsaw too) */
            for (int i = 0; i < MAX_PEDS; i++) {
                Ped *pd = &ps->p[i];
                if (!pd->active || pd->state == PED_DEAD || pd->state == PED_FLY) continue;
                Vec3 d = v3_sub(pd->a.pos, hero->pos);
                f32 dl = sqrtf(d.x * d.x + d.z * d.z);
                f32 reach = melee_reach(c->weapon); /* the sword reaches further, the chainsaw further still */
                int giant = c->power == PU_GIANT; /* the giant swings wide: everyone close round him, all the way round */
                if (peds_loyal(ps, i)) continue; /* (never his own pirates - round 68: before only with the giant; a sword/saw killed mercs) */
                if (giant) reach *= 2.6f;
                /* round 44: anyone pressed up against him is hit whatever the angle, the rest in a wide half circle in front
                 * (before: only straight ahead, and someone standing "inside" him was missed) */
                if (dl < reach && fabsf(d.y) < (giant ? 5.0f : 3.2f) && (giant || dl < 2.4f || (d.x * f.x + d.z * f.z) / dl > -0.05f)) {
                    int knife = c->weapon == WPN_KNIFE || c->weapon == WPN_SAW; /* (one cut kills) */
                    Vec3 away = giant && dl > 0.3f ? v3(d.x / dl, 0, d.z / dl) : f; /* (the giant knocks them outwards) */
                    f32 gs = c->weapon == WPN_FIST ? gym_strength() : 0.0f; /* 18-12: big arms from the gym - the fist hits harder,
                                                                              * they fly further, one punch kills from 0.5, at the top almost out of sight */
                    int fd = gs >= 0.15f ? 99 : 1; /* (one good set: one punch kills) */
                    f32 gpush = 16.0f + 340.0f * powf(gs, 1.2f); /* (one set ~160: high and far; the top ~350: out of sight) */
                    if (TESTENV("BRW_LOGGYM") && c->weapon == WPN_FIST) LOG("fist: strength %.2f - ped %d takes %d, pushed %.0f", gs, i, fd, gpush);
                    peds_hurt(ps, i, knife ? 99 : c->weapon == WPN_PICK ? 2 : giant ? MAX(2, fd) : fd, away, giant ? 160.0f * (1.0f + 2.0f * gs * gs) : knife ? 6.0f : gpush); /* knife: one stab */
                    if (gs > 0.05f) combat_kick(c, 0.3f + 0.9f * gs, 0.5f + 0.5f * gs, 0.15f + 0.2f * gs); /* (a big-arm punch: the camera jolts) */
                    sfx |= CSFX_PUNCH_HIT | (gs > 0.05f ? CSFX_POW : 0);
                }
            }
            /* round 50: cars can be struck too - 5 punches / 3 sword cuts finish an ordinary car (2 lives); it hops and flashes */
            for (int k = 0; tr && k < tr->n; k++) {
                TrafficCar *tc = &tr->cars[k];
                if (!tc->active || tc->hp <= 0 || tc->frozen_t > 0) continue;
                Vec3 d = v3_sub(tc->pos, hero->pos);
                f32 dl = sqrtf(d.x * d.x + d.z * d.z), reach = melee_reach(c->weapon) + 3.0f;
                if (c->power == PU_GIANT) reach *= 2.0f;
                if (dl > reach || fabsf(d.y) > 4.0f || (dl > 3.5f && (d.x * f.x + d.z * f.z) / dl < 0.3f)) continue;
                tc->dents += c->weapon == WPN_SAW ? 9.0f : c->weapon == WPN_KNIFE ? 0.67f : 0.4f; /* (the chainsaw: wrecked) */
                if (c->power == PU_GIANT) tc->dents += 1.0f;
                if (c->weapon == WPN_FIST) tc->dents += 3.0f * gym_strength(); /* (18-12: big arms dent cars faster) */
                while (tc->dents >= 0.999f && tc->hp > 0) { tc->dents -= 1.0f; tc->hp--; tc->hero_hit = 1; }
                tc->hit_t = 0.3f;
                if (tc->boff.y < 0.3f) tc->bvel.y = MAX(tc->bvel.y, 5.0f); /* a little hop */
                tc->bvel = v3_add(tc->bvel, v3_scale(f, 2.0f));
                tc->stun = MAX(tc->stun, 1.0f);
                tc->shot = 1; /* (the driver gets out, as when shot) */
                sfx |= CSFX_PUNCH_HIT | (c->weapon == WPN_FIST && gym_strength() > 0.05f ? CSFX_POW : 0);
                if (TESTENV("BRW_LOGPUNCHCAR")) LOG("punch car %d: hp %d dents %.2f", k, tc->hp, tc->dents);
                break; /* (one car a blow) */
            }
            if (sfx & CSFX_POW) { /* 18-12: a see-through little blast where the big fist lands */
                int j = 0;
                for (int k = 0; k < 4; k++) if (c->pow[k].t <= 0) { j = k; break; } else if (c->pow[k].t > c->pow[j].t) j = k;
                c->pow[j].p = v3_add(hero->pos, v3(f.x * 3.0f, 2.4f, f.z * 3.0f)), c->pow[j].t = 0.001f, c->pow[j].s = 0.7f + 0.8f * gym_strength();
            }
            if (sfx & CSFX_PUNCH_HIT) { peds_alarm(ps, hero->pos, 35.0f); combat_kick(c, 0.15f, 0.4f, 0.08f); }
        }
    } else {
        hero->punch = 0;
    }
    c->aim_t -= dt;
    hero->aim = (!IS_MELEE(c->weapon) && c->aim_t > 0) ? MIN(1.0f, hero->aim + dt * 8) : MAX(0.0f, hero->aim - dt * 4);
    fire = fire || fire_held; /* 21-12: every weapon keeps going while the button is held (each at its own pace: cool) -
                               * before only the minigun (k_wpn .hold) */
    if (!fire || c->cool > 0) return sfx;
    if (IS_MELEE(c->weapon)) {
        /* melee aim: he turns to the nearest one within reach (x1.5) roughly in front or right beside him - not his own */
        Vec3 hf = fwd_of(hero);
        f32 reach = melee_reach(c->weapon) * 1.5f, bd = 1e9f;
        g_melee_f = hf;
        for (int i = 0; i < MAX_PEDS; i++) {
            const Ped *pd = &ps->p[i];
            if (!pd->active || pd->state == PED_DEAD || pd->state == PED_FLY || peds_loyal(ps, i)) continue;
            Vec3 d = v3_sub(pd->a.pos, hero->pos);
            f32 dl = sqrtf(d.x * d.x + d.z * d.z);
            if (dl > reach || dl < 0.05f || fabsf(d.y) > 3.2f) continue;
            f32 fr = (d.x * hf.x + d.z * hf.z) / dl, score = dl - fr * 1.5f; /* (nearest, and a little in favour of in front) */
            if ((fr > -0.2f || dl < 2.6f) && score < bd) bd = score, g_melee_f = v3(d.x / dl, 0, d.z / dl);
        }
        if (bd < 1e8f) hero->yaw = atan2f(-g_melee_f.z, g_melee_f.x);
        c->punch_t = 0.32f;
        c->punched = 0;
        c->cool = c->weapon == WPN_SAW ? 0.42f : 0.38f;
        return sfx | (c->weapon == WPN_SAW ? CSFX_SAW : CSFX_PUNCH);
    }
    /* ranged: aim at the nearest standing pedestrian roughly in front, else straight ahead */
    c->cool = k_wpn[c->weapon].cool;
    c->aim_t = 1.0f;
    int best = -1, point_blank = 0;
    f32 bs = 1e9f;
    Vec3 f = fwd_of(hero);
    for (int i = 0; i < MAX_PEDS; i++) { /* an attacker right next to him (on top of him in a fist / knife fight) first */
        const Ped *pd = &ps->p[i];
        if (!pd->active || pd->state != PED_WALK || peds_loyal(ps, i)) continue;
        if (!(pd->hostile || pd->brawl_t > 0 || pd->berserk)) continue;
        Vec3 d = v3_sub(pd->a.pos, hero->pos);
        f32 dd = d.x * d.x + d.z * d.z;
        if (dd < 5.5f * 5.5f && fabsf(d.y) < 4.0f && dd < bs) { bs = dd; best = i; point_blank = 1; }
    }
    if (point_blank) bs = -1.0f; /* nothing else gets picked */
    for (int i = 0; i < MAX_PEDS && !point_blank; i++) {
        const Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD) continue;
        Vec3 d = v3_sub(pd->a.pos, hero->pos);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, cs = (d.x * f.x + d.z * f.z) / dl;
        if (peds_loyal(ps, i)) continue; /* never aim at his own pirates */
        if (c->weapon == WPN_FLAME && pd->slimed_t > 0) continue; /* (already burning / slimed: the next one) */
        int angry = pd->hostile || pd->brawl_t > 0 || pd->berserk;
        if (dl > SHOT_RANGE || cs < (angry ? 0.55f : 0.82f)) continue;
        f32 score = dl * (2.0f - cs) * (angry ? 0.35f : 1.0f); /* aim assist: the ones attacking you first */
        if (pd->frozen_t > 0) score *= 3.0f; /* (an ice block last: it can be shattered, but others come first) */
        if (score >= bs) continue;
        Vec3 eye = v3_add(hero->pos, v3(0, 3.0f, 0)), tp = v3_add(pd->a.pos, v3(0, pd->state == PED_WALK ? 2.4f : 0.8f, 0));
        if (world_raycast(w, eye, tp) < 0.98f) { /* hidden: maybe the head shows (behind a counter) */
            tp.y += 1.4f;
            if (pd->state != PED_WALK || world_raycast(w, eye, tp) < 0.98f) continue;
        }
        bs = score;
        best = i;
    }
    int best_car = -1;
    for (int k = 0; tr && k < tr->n; k++) { /* cars too */
        const TrafficCar *tc = &tr->cars[k];
        if (!tc->active || tc->hp <= 0 || (c->weapon == WPN_FLAME && tc->burn_t > 0)) continue; /* (the flamethrower: on to the next one) */
        Vec3 d = v3_sub(tc->pos, hero->pos);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, cs = (d.x * f.x + d.z * f.z) / dl;
        if (dl > SHOT_RANGE || cs < 0.85f) continue;
        f32 score = dl * (2.0f - cs) + 4.0f; /* people first when equally close */
        if (score >= bs) continue;
        if (world_raycast(w, v3_add(hero->pos, v3(0, 3, 0)), v3_add(tc->pos, v3(0, 2, 0))) < 0.98f) continue;
        bs = score;
        best_car = k;
    }
    int big = 0;
    Vec3 big_p = c->big_at;
    if (c->big_r > 0 && !point_blank) { /* a giant in front of him: it is hard to miss */
        Vec3 d = v3_sub(c->big_at, hero->pos);
        f32 dl = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, cs = (d.x * f.x + d.z * f.z) / dl, out = MAX(dl - c->big_r, 0.0f);
        if (hero->draw_scale > 1.5f) big = out < SHOT_RANGE * 3.0f && cs > 0.2f; /* (as big himself: over the houses, and before the little ones) */
        else {
            int hurts = c->weapon != WPN_MUSKET && c->weapon != WPN_FREEZE && c->weapon != WPN_SLIME && (c->weapon != WPN_FLAME || out < FLAME_RANGE * 1.4f), close = 0;
            if (best >= 0) { /* (somebody after him right here is still more urgent) */
                const Ped *pd = &ps->p[best];
                close = (pd->hostile || pd->brawl_t > 0 || pd->berserk) && v3_dist_xz(pd->a.pos, hero->pos) < 10.0f;
            }
            cs = MAX(cs, c->big_look); /* (he or the camera faces it: before cars and people, however near they are) */
            if (hurts && !close && out < GIANT_RANGE && cs > (out < SHOT_RANGE ? 0.85f : 0.93f)) big = 1;
            else big = out < SHOT_RANGE && cs > 0.7f && out * 0.4f < bs;
            Vec3 from = v3_add(hero->pos, v3(0, 3, 0));
            if (big && world_raycast(w, from, big_p) < 0.98f) big_p = c->big_top, big = world_raycast(w, from, big_p) > 0.98f;
        }
        if (big) best = best_car = -1, hero->yaw = atan2f(-d.z, d.x), f = fwd_of(hero);
    }
    if (best_car >= 0) best = -1;
    if (best_car >= 0) { /* turn to the car */
        Vec3 d = v3_sub(tr->cars[best_car].pos, hero->pos);
        hero->yaw = atan2f(-d.z, d.x);
        f = fwd_of(hero);
    }
    if (best >= 0) { /* turn to the target */
        Vec3 d = v3_sub(ps->p[best].a.pos, hero->pos);
        hero->yaw = atan2f(-d.z, d.x);
        f = fwd_of(hero);
    }
    hero->aim = 1.0f;
    if (c->power != PU_AMMO || (c->ammo_odd ^= 1)) { /* double ammo: every second shot is free */
        c->amm[c->weapon]--;
    }
    if (c->weapon == WPN_MINIGUN) { /* spray */
        static u32 spray = 12345u; /* (a small LCG: the old formula went negative on the island and always veered left) */
        spray = spray * 1103515245u + 12345u;
        f32 sp = 0.06f * (f32)((int)((spray >> 16) % 7u) - 3);
        f = v3_norm(v3(f.x - f.z * sp, 0, f.z + f.x * sp));
    }
    const f32 hsc = hero->draw_scale > 0 ? hero->draw_scale : 1.0f; /* (17-12: GIGA-Redbeard - his weapons and their fire as big as him) */
    Vec3 muzzle = v3_add(actor_hand(hero), v3_scale(v3_add(v3_scale(f, 1.6f), v3(0, 0.3f, 0)), hsc));
    Vec3 target = best >= 0 ? v3_add(ps->p[best].a.pos, v3(0, ps->p[best].state == PED_WALK ? 2.4f : 0.8f, 0))
                            : best_car >= 0 ? v3_add(tr->cars[best_car].pos, v3(0, 2.0f, 0)) : big ? big_p : v3_add(muzzle, v3_scale(f, SHOT_RANGE));
    if (best >= 0 && world_raycast(w, muzzle, target) < 0.98f && ps->p[best].state == PED_WALK) target.y += 1.4f; /* aim at the head */
    f32 hit = world_raycast(w, muzzle, target);
    if (point_blank) hit = 1.0f; /* he's right there */
    Vec3 end = v3_add(muzzle, v3_scale(v3_sub(target, muzzle), MIN(hit, 1.0f)));
    if (c->weapon == WPN_BAZOOKA) { /* the rocket flies on its own (the game moves it and blows it up) */
        c->rocket_a = muzzle;
        c->rocket_dir = v3_norm(v3_sub(target, muzzle));
        c->rocket_new = 1, c->rocket_big = big;
        if (c->amm[WPN_BAZOOKA] <= 0) message(c, "[BAZOOKA][X] NO MORE ROCKETS");
        return sfx | CSFX_SHOT;
    }
    if (c->weapon == WPN_LASER) { /* the beam goes on through people and cars (not walls): everyone on the line is hit */
        Vec3 dir = v3_norm(v3_sub(target, muzzle));
        f32 lr = big ? v3_len(v3_sub(target, muzzle)) + 5.0f : LASER_RANGE, reach = lr * world_raycast(w, muzzle, v3_add(muzzle, v3_scale(dir, lr)));
        Vec3 lend = v3_add(muzzle, v3_scale(dir, reach));
        combat_laser(c, muzzle, lend);
        c->shot_a = muzzle;
        c->shot_b = lend;
        c->nshot++;
        combat_kick(c, 0.1f, 0.25f, 0.06f);
        int n = 0;
        for (int i = 0; i < MAX_PEDS; i++) {
            Ped *pd = &ps->p[i];
            if (!pd->active || pd->state == PED_DEAD || peds_loyal(ps, i)) continue; /* (never his pirate friends) */
            Vec3 q = v3_add(pd->a.pos, v3(0, pd->state == PED_WALK ? 2.4f : 0.8f, 0)), pq = v3_sub(q, muzzle);
            f32 t = v3_dot(pq, dir);
            if (t < 0 || t > reach) continue;
            if (v3_len(v3_sub(pq, v3_scale(dir, t))) < 1.6f) { peds_hurt(ps, i, 2 * (c->power == PU_GIANT ? 2 : 1), dir, 14.0f); n++; }
        }
        for (int k = 0; tr && k < tr->n; k++) {
            TrafficCar *tc = &tr->cars[k];
            if (!tc->active || tc->hp <= 0) continue;
            Vec3 pq = v3_sub(v3_add(tc->pos, v3(0, 2, 0)), muzzle);
            f32 t = v3_dot(pq, dir);
            if (t < 0 || t > reach || v3_len(v3_sub(pq, v3_scale(dir, t))) > 3.2f) continue;
            tc->hp -= 2, tc->hero_hit = 1;
            tc->stun = 1.0f;
            tc->shot = 1;
        }
        (void)n;
        peds_alarm(ps, hero->pos, 60.0f);
        if (c->amm[WPN_LASER] <= 0) message(c, "[LASER][X] THE LASER CANNON IS EMPTY");
        return sfx | CSFX_SHOT;
    }
    if (c->weapon == WPN_FLAME) { /* round 47: a long tongue of fire - everyone and every car on it catches fire */
        Vec3 dir = f;
        if (best >= 0 || best_car >= 0 || big) {
            Vec3 d = v3_sub(target, muzzle);
            f32 dl = v3_len(d);
            if (dl > 0.5f && dl - (big ? c->big_r : 0) < FLAME_RANGE * hsc * 1.4f) dir = v3_scale(d, 1.0f / dl);
        }
        Vec3 fm = v3_add(actor_hand(hero), v3_scale(v3_add(v3_scale(f, 2.7f), v3(0, 0.25f, 0)), hsc)); /* (the nozzle's tip) */
        if (hsc > 1.5f && !big) { /* GIGA: down at the ground in front of him (the little people are down there) */
            Vec3 g = v3_add(hero->pos, v3_scale(f, (fm.y - hero->pos.y) * 1.3f));
            dir = v3_norm(v3_sub(g, fm));
        }
        f32 reach = FLAME_RANGE * hsc * MIN(1.0f, world_raycast(w, fm, v3_add(fm, v3_scale(dir, FLAME_RANGE * hsc))));
        c->flame_a = fm;
        c->flame_b = v3_add(fm, v3_scale(dir, reach));
        c->flame_t = 0.3f;
        c->flame_new = 1;
        c->shot_a = fm;
        c->shot_b = c->flame_b;
        c->nshot++;
        combat_kick(c, 0.03f, 0.15f, 0.2f);
        int n = 0, ncar = 0;
        for (int i = 0; i < MAX_PEDS; i++) {
            Ped *pd = &ps->p[i];
            if (!pd->active || pd->state != PED_WALK || pd->slimed_t > 0 || peds_loyal(ps, i)) continue; /* (never his pirate friends) */
            Vec3 pq = v3_sub(v3_add(pd->a.pos, v3(0, 2.0f, 0)), fm);
            f32 t = v3_dot(pq, dir);
            if (t < -1.0f || t > reach + 1.0f) continue;
            if (v3_len(v3_sub(pq, v3_scale(dir, t))) < (1.6f + t / hsc * 0.07f) * hsc) { peds_ignite(ps, i); n++; } /* (the fire spreads out; GIGA: a wide one) */
        }
        for (int k = 0; tr && k < tr->n; k++) {
            TrafficCar *tc = &tr->cars[k];
            if (!tc->active || tc->hp <= 0 || tc->burn_t > 0) continue;
            Vec3 pq = v3_sub(v3_add(tc->pos, v3(0, 2, 0)), fm);
            f32 t = v3_dot(pq, dir);
            if (t < -1.0f || t > reach + 2.0f || v3_len(v3_sub(pq, v3_scale(dir, t))) > (3.4f + t / hsc * 0.07f) * hsc) continue;
            tc->burn_t = 4.0f, tc->hero_hit = 1; /* burns for a while, then blows up (traffic.c) */
            ncar++;
        }
        if (TESTENV("BRW_AUTOFIRE")) LOG("flame: reach %.1f, %d people and %d cars set on fire, %d left", reach, n, ncar, c->amm[WPN_FLAME]);
        peds_alarm(ps, hero->pos, 50.0f);
        if (c->amm[WPN_FLAME] <= 0) message(c, "[FIRE][X] THE FLAMETHROWER IS EMPTY");
        return sfx | CSFX_FLAME;
    }
    if (c->weapon == WPN_MUSKET || c->weapon == WPN_FREEZE) { /* no damage: a pirate / an ice block */
        int musket = c->weapon == WPN_MUSKET;
        combat_tracer(c, muzzle, end);
        c->shot_a = muzzle;
        c->shot_b = end;
        c->nshot++;
        combat_kick(c, musket ? 0.3f : 0.1f, musket ? 0.6f : 0.25f, 0.1f);
        /* (no bang at the muzzle - it looked like an explosion on Redbeard himself; a few sparkles there now, round 41) */
        if (musket) { combat_magic_size(c, muzzle, 0.5f); sfx |= CSFX_MUSKET; } /* (and a pirate's "ARRR!": drive.c) */
        if (TESTENV("BRW_AUTOFIRE")) LOG("special shot (%s): target %d ray %.2f", musket ? "musket" : "freeze", best, hit);
        if (best >= 0 && hit >= 0.98f) {
            if (musket) peds_convert(ps, best);
            else if (ps->p[best].frozen_t > 0) { /* shot again: the ice block shatters (no need to change weapon) */
                combat_magic(c, v3_add(ps->p[best].a.pos, v3(0, 2.0f, 0)));
                peds_hurt(ps, best, 1, v3(0, 0, 0), 0);
            } else peds_freeze(ps, best, ICE_HOLD + ICE_MELT);
        }
        if (!musket && best_car >= 0 && hit >= 0.95f) { /* a whole car in ice */
            TrafficCar *tc = &tr->cars[best_car];
            if (tc->frozen_t > 0) { combat_magic(c, v3_add(tc->pos, v3(0, 2.5f, 0))); tc->active = 0; tc->frozen_t = 0; }
            else { tc->frozen_t = ICE_HOLD + ICE_MELT; tc->speed = 0; tc->stun = 0; }
            if (TESTENV("BRW_AUTOFIRE")) LOG("special shot: car %d frozen %.1f", best_car, tc->frozen_t);
        }
        if (c->amm[c->weapon] <= 0) message(c, musket ? "[MUSKET][X] THE PIRATE MUSKET IS EMPTY" : "[ICE][X] THE FREEZE GUN IS EMPTY");
        return sfx | CSFX_SHOT;
    }
    if (c->weapon == WPN_SLIME) { /* a blob of slime lobbed at the target (or ahead): a puddle where it lands */
        int k = 0;
        for (int q = 0; q < 4; q++) if (c->blob[q].t <= 0) { k = q; break; }
        Vec3 to = best >= 0 || best_car >= 0 ? target : v3_add(muzzle, v3_scale(f, 28.0f));
        f32 dist = v3_len(v3_sub(to, muzzle)), T = 0.35f + dist / 70.0f, G = 30.0f;
        c->blob[k].p = muzzle;
        c->blob[k].v = v3((to.x - muzzle.x) / T, (to.y - 2.0f - muzzle.y + 0.5f * G * T * T) / T, (to.z - muzzle.z) / T);
        c->blob[k].t = 3.0f;
        c->nshot++;
        c->shot_a = c->shot_b = muzzle;
        combat_kick(c, 0.08f, 0.2f, 0.06f);
        if (c->amm[WPN_SLIME] <= 0) message(c, "[SLIME][X] THE SLIME GUN IS EMPTY");
        return sfx | CSFX_SHOT;
    }
    if (c->weapon == WPN_BOW) combat_arrow(c, muzzle, end);
    else combat_tracer(c, muzzle, end);
    c->shot_a = muzzle;
    c->shot_b = end;
    c->nshot++;
    combat_kick(c, c->weapon == WPN_MINIGUN ? 0.06f : 0.12f, c->weapon == WPN_MINIGUN ? 0.2f : 0.3f, 0.07f);
    if (TESTENV("BRW_AUTOFIRE"))
        LOG("shot: target %d at %.0f %.0f %.0f ray %.2f muzzle %.1f %.1f %.1f", best, target.x, target.y, target.z, hit, muzzle.x,
            muzzle.y, muzzle.z);
    int dmg = (c->weapon == WPN_BOW ? (c->ntr % 4 == 0 ? 0 : 1) : 1) * (c->power == PU_GIANT ? 2 : 1); /* an arrow sometimes only grazes */
    if (best >= 0 && hit >= 0.98f) peds_hurt(ps, best, dmg, f, c->power == PU_GIANT ? 90.0f : 9.0f);
    if (best_car >= 0 && hit >= 0.95f) {
        tr->cars[best_car].hp--, tr->cars[best_car].hero_hit = 1;
        tr->cars[best_car].stun = 1.0f;
        tr->cars[best_car].shot = 1;
    }
    peds_alarm(ps, hero->pos, 60.0f);
    if (c->amm[c->weapon] <= 0) message(c, "[AMMO][X] NO MORE SHOTS");
    return sfx | (c->weapon == WPN_BOW ? CSFX_PUNCH : CSFX_SHOT);
}

static f32 g_wsc = 1.0f; /* 17-12: the hero's guns drawn this much bigger (GIGA-Redbeard) */
static void draw_gun(const Model *gun, Vec3 hand, f32 yaw, f32 aim) {
    if (!gun) return;
    f32 c = cosf(yaw), s = sinf(yaw), pitch = (1.0f - aim) * 1.2f, cp = cosf(pitch), sp = sinf(pitch);
    Vec3 fx = v3(c * cp, -sp, -s * cp), up = v3(c * sp, cp, -s * sp), sd = v3_cross(fx, up);
    fx = v3_scale(fx, g_wsc), up = v3_scale(up, g_wsc), sd = v3_scale(sd, g_wsc);
    Mat4 m = {{fx.x, fx.y, fx.z, 0, up.x, up.y, up.z, 0, sd.x, sd.y, sd.z, 0, hand.x, hand.y, hand.z, 1}};
    r_draw_model(gun, &m);
}

static void draw_pistol(Vec3 hand, f32 yaw, f32 aim) {
    if (!g_pistol) return;
    f32 c = cosf(yaw), s = sinf(yaw);
    f32 pitch = (1.0f - aim) * 1.2f; /* hanging hand: the barrel points down */
    f32 cp = cosf(pitch), sp = sinf(pitch);
    Vec3 fx = v3(c * cp, -sp, -s * cp), up = v3(c * sp, cp, -s * sp), sd = v3_cross(fx, up);
    fx = v3_scale(fx, g_wsc), up = v3_scale(up, g_wsc), sd = v3_scale(sd, g_wsc);
    Mat4 m = {{fx.x, fx.y, fx.z, 0, up.x, up.y, up.z, 0, sd.x, sd.y, sd.z, 0, hand.x, hand.y, hand.z, 1}};
    r_draw_model(g_pistol, &m);
}

/* 16-12: one weapon standing on its own (the gun shop's displays), turned to yaw */
static void draw_weapon_model(int wpn, Vec3 p, f32 yaw) {
    if (wpn == WPN_PISTOL) { draw_pistol(p, yaw, 1.0f); return; }
    const Model *m = wpn == WPN_BOW ? g_bow : wpn == WPN_MINIGUN ? g_minigun : wpn == WPN_KNIFE ? g_knife : wpn == WPN_BAZOOKA ? g_bazooka
                   : wpn == WPN_LASER ? g_laser_gun : wpn == WPN_MUSKET ? g_musket : wpn == WPN_SLIME ? g_slimegun : wpn == WPN_FREEZE ? g_freezegun
                   : wpn == WPN_FLAME ? g_flamegun : wpn == WPN_SAW ? g_saw : NULL;
    if (!m) return;
    f32 sc = wpn == WPN_KNIFE ? 1.5f : wpn == WPN_LASER ? 1.8f : wpn == WPN_MUSKET ? 1.3f : wpn == WPN_SAW || wpn == WPN_MINIGUN || wpn == WPN_BAZOOKA ? 1.0f : 1.6f;
    f32 dy = wpn == WPN_BAZOOKA ? 0.3f : wpn == WPN_KNIFE ? 0.4f : 0.0f;
    f32 cs = cosf(yaw) * sc, sn = sinf(yaw) * sc;
    Mat4 mx = {{cs, 0, -sn, 0, 0, sc, 0, 0, sn, 0, cs, 0, p.x, p.y + dy, p.z, 1}};
    r_draw_model(m, &mx);
}

/* an ice block round a frozen traffic car (its matrix: x forward, z side), melting from the top during the last ICE_MELT s */
void combat_ice_man(Vec3 p, f32 k) { /* the ice block round a figure standing at p, k 0..1 of its height */
    if (!g_ice || k <= 0) return;
    Mat4 m = {{1, 0, 0, 0, 0, k, 0, 0, 0, 0, 1, 0, p.x, p.y - 0.1f, p.z, 1}};
    r_draw_model(g_ice, &m);
}
void combat_ice_car(const Mat4 *cm, f32 frozen_t) {
    if (!g_ice || frozen_t <= 0) return;
    f32 k = MIN(1.0f, frozen_t / ICE_MELT) * 0.95f, fx = 3.7f, sz = 2.0f;
    Mat4 m = {{cm->m[0] * fx, cm->m[1] * fx, cm->m[2] * fx, 0, 0, k, 0, 0, cm->m[8] * sz, cm->m[9] * sz, cm->m[10] * sz, 0,
               cm->m[12], cm->m[13] - 0.1f, cm->m[14], 1}};
    r_draw_model(g_ice, &m);
}

/* round 55h: the chainsaw in both hands (between them; held up at an angle, swung down with the strike - punch) */
static void draw_saw(const Actor *a) {
    if (!g_saw) return;
    Vec3 h = v3_scale(v3_add(actor_hand_s(a, 0), actor_hand_s(a, 1)), 0.5f);
    f32 cy = cosf(a->yaw), sy = sinf(a->yaw), pt = 0.55f - 1.0f * a->held_punch, cp = cosf(pt), sp = sinf(pt);
    f32 s = a->draw_scale > 0 ? a->draw_scale : 1.0f;
    Vec3 fx = v3(cy * cp, sp, -sy * cp), up = v3(-cy * sp, cp, sy * sp), sd = v3_cross(fx, up);
    fx = v3_scale(fx, s), up = v3_scale(up, s), sd = v3_scale(sd, s);
    Mat4 m = {{fx.x, fx.y, fx.z, 0, up.x, up.y, up.z, 0, sd.x, sd.y, sd.z, 0, h.x, h.y, h.z, 1}};
    r_draw_model(g_saw, &m);
}

/* 17-12: the pickups (coins, guns on the ground) - drawn before the people (drive.c): on the 3DS a crowd of figures lying about
 * could use up the frame's draws and the coins, drawn last, vanished ("I can pick them up but not see them") */
void combat_draw_pickups(Combat *c, f32 time) {
    for (int i = 0; i < c->npick; i++) { /* spinning pistols and coins on the ground */
        f32 yaw = time * 2.0f + i;
        Vec3 p = v3_add(c->pick[i].pos, v3(0, 1.4f + 0.3f * sinf(time * 3.0f + i), 0));
        if (c->pick[i].wpn == WPN_SAW && g_saw) { /* round 55h: the chainsaw lying there, turning */
            f32 cs = cosf(yaw), sn = sinf(yaw);
            Mat4 m = {{cs, 0, -sn, 0, 0, 1, 0, 0, sn, 0, cs, 0, p.x, p.y + 0.6f, p.z, 1}};
            r_draw_model(g_saw, &m);
        } else if (c->pick[i].wpn == WPN_KNIFE && g_knife) {
            f32 cs = cosf(yaw), sn = sinf(yaw);
            Mat4 m = {{cs * 1.5f, 0, -sn * 1.5f, 0, 0, 1.5f, 0, 0, sn * 1.5f, 0, cs * 1.5f, 0, p.x, p.y + 0.5f, p.z, 1}};
            r_draw_model(g_knife, &m);
        } else if (c->pick[i].wpn == WPN_BOW && g_bow) {
            f32 cs = cosf(yaw), sn = sinf(yaw);
            Mat4 m = {{cs, 0, -sn, 0, 0, 1, 0, 0, sn, 0, cs, 0, p.x, p.y + 1.0f, p.z, 1}};
            r_draw_model(g_bow, &m);
        } else if (c->pick[i].wpn == WPN_LASER && g_laser_gun) { /* the same laser gun the space people hold, bigger */
            f32 cs = cosf(yaw) * 1.8f, sn = sinf(yaw) * 1.8f;
            Mat4 m = {{cs, 0, -sn, 0, 0, 1.8f, 0, 0, sn, 0, cs, 0, p.x, p.y + 0.3f, p.z, 1}};
            r_draw_model(g_laser_gun, &m);
        } else if (c->pick[i].gold && g_coin) {
            f32 cs = cosf(yaw * 1.5f), sn = sinf(yaw * 1.5f), s = 1.0f + 0.25f * (c->pick[i].gold - 1), age = 120.0f - c->pick[i].life;
            p.y += c->pick[i].lift + MAX(0.0f, 0.95f * s - 1.2f); /* (a big one stands on the ground, not in it) */
            if (c->pick[i].gold >= 10) p.y += MAX(0.0f, 40.0f - 35.0f * age * age); /* and comes down from above */
            Mat4 m = {{cs * s, 0, -sn * s, 0, 0, s, 0, 0, sn * s, 0, cs * s, 0, p.x, p.y + 0.4f, p.z, 1}};
            r_draw_model(g_coin, &m);
        } else if (c->pick[i].wpn > WPN_FIST && c->pick[i].wpn != WPN_PISTOL && c->pick[i].wpn != WPN_PICK) {
            draw_weapon_model(c->pick[i].wpn, v3_add(p, v3(0, 0.6f, 0)), yaw);
        } else {
            draw_pistol(p, yaw, 1.0f);
        }
    }
}

static f32 chest_yaw(Vec3 p) { /* (a safe's heading: from its place - fixed, no random number) */
    u32 h = (u32)(int)(p.x * 7.0f) * 73856093u ^ (u32)(int)(p.z * 7.0f) * 19349663u;
    return (f32)(h % 628u) * 0.01f;
}
void combat_gas(Vec3 p, f32 r, f32 t, f32 a) {
    static const signed char at[6][3] = {{0, 0, 0}, {8, 1, 2}, {-7, 2, 5}, {1, 3, -8}, {-4, 6, -3}, {5, 5, 6}};
    if (!g_gas) return;
    r_depth_write(0);
    r_model_alpha((int)(255.0f * a) + 1);
    for (int i = 0; i < 6; i++) {
        f32 s = r * (0.62f + 0.08f * sinf(t * 1.7f + i * 2.1f)), k = r * 0.075f;
        draw_scaled(g_gas, v3(p.x + at[i][0] * k + 0.4f * sinf(t + i), p.y + at[i][1] * k * 0.8f + t * 0.15f, p.z + at[i][2] * k), s, s * 0.75f, s);
    }
    r_model_alpha(255);
    r_depth_write(1);
}

void combat_draw(Combat *c, const Actor *hero, int on_foot, const Peds *ps, f32 time) {
    if (TESTENV("BRW_RACK")) { /* test: the models side by side in the air from x,y,z on (screenshots) */
        const Model *r[] = {g_pistol, g_musket, g_laser_gun, g_slimegun, g_freezegun, g_flamegun, g_bazooka, g_minigun, g_knife, g_saw, g_bow, g_arrow, g_bottle, g_tnt, g_ammobox, g_spkcone, g_coin, trophies_model(0), trophies_model(1), trophies_model(2), trophies_model(3)};
        f32 x = 0, y = 0, z = 0;
        sscanf(TESTENV("BRW_RACK"), "%f,%f,%f", &x, &y, &z);
        for (int k = 0; k < (int)(sizeof r / sizeof *r); k++) {
            Mat4 t = m4_translate(v3(x + (f32)(k % 7) * 5.6f, y - (f32)(k / 7) * 4.6f, z)), o = m4_rot_y(k % 7 == 1 && k < 7 ? 0.3f : 0.5f), xf = m4_mul(&t, &o);
            if (r[k]) r_draw_model(r[k], &xf);
        }
    }
    draw_fx(c);
    extern const World *g_combat_world;
    extern Vec3 g_atmos_eye; /* (atmos.c: this frame's eye - things on the Ice Planet are hidden from below it) */
    for (int i = 0; g_combat_world && i < g_combat_world->nchests && i < MAX_CHESTS; i++) { /* 22-12: the money safes (open and empty
                                                                                           * while they fill up again) */
        Vec3 p = g_combat_world->chests[i], e = v3_sub(p, g_atmos_eye);
        if (e.x * e.x + e.z * e.z > 260.0f * 260.0f || world_planet_hides(g_combat_world, g_atmos_eye, p)) continue;
        safe_draw(p, chest_yaw(p), 0.85f, c->chest_taken[i]);
        if (!c->chest_taken[i]) combat_marker(v3_add(p, v3(0, 1.0f, 0)), time);
    }
    for (int k = 0; k < 2; k++) /* the rare little safes on the paths (no arrow: you have to find them) */
        if (c->mini[k].life > 0) safe_draw(c->mini[k].p, chest_yaw(c->mini[k].p), 0.6f, 0);
    for (int k = 0; k < c->npu; k++) { /* power-up bricks: spinning, bobbing */
        if (c->pu[k].wait > 0 || !g_pu[c->pu[k].type] || world_planet_hides(g_combat_world, g_atmos_eye, c->pu[k].p)) continue;
        f32 a = time * 1.8f + k, cy = cosf(a) * 2.4f, sy = sinf(a) * 2.4f;
        Vec3 p = v3_add(c->pu[k].p, v3(0, 2.2f + 0.5f * sinf(time * 3.0f + k), 0));
        Mat4 m = {{cy, 0, -sy, 0, 0, 2.4f, 0, 0, sy, 0, cy, 0, p.x, p.y, p.z, 1}};
        draw_scaled(g_ring, v3(c->pu[k].p.x, c->pu[k].p.y + 0.7f, c->pu[k].p.z), 3.0f, 1, 3.0f);
        r_draw_model(g_pu[c->pu[k].type], &m);
    }
    g_wsc = hero->draw_scale > 0 ? hero->draw_scale : 1.0f;
    if (on_foot && c->weapon == WPN_PISTOL && c->amm[WPN_PISTOL] > 0 && c->dead_t <= 0)
        draw_pistol(actor_hand(hero), hero->yaw, hero->aim);
    if (on_foot && c->weapon == WPN_LASER && c->amm[WPN_LASER] > 0 && c->dead_t <= 0)
        draw_gun(g_laser_gun, actor_hand(hero), hero->yaw, hero->aim);
    if (on_foot && c->dead_t <= 0 && (c->weapon == WPN_MUSKET || c->weapon == WPN_SLIME || c->weapon == WPN_FREEZE || c->weapon == WPN_FLAME) && HAVE(c, c->weapon))
        draw_gun(c->weapon == WPN_MUSKET ? g_musket : c->weapon == WPN_SLIME ? g_slimegun : c->weapon == WPN_FLAME ? g_flamegun : g_freezegun, actor_hand(hero), hero->yaw, hero->aim);
    const f32 fsc = g_wsc;
    g_wsc = 1.0f;
    if (c->flame_t > 0 && g_fire) { /* the tongue of fire: blobs racing out along it, growing, flickering */
        Vec3 d = v3_sub(c->flame_b, c->flame_a);
        f32 k = MIN(1.0f, c->flame_t / 0.12f);
        for (int i = 0; i < 12; i++) {
            f32 t = fmodf((f32)i / 12.0f + time * 2.6f, 1.0f), s = (0.45f + t * 1.9f) * k * (1.0f + 0.25f * sinf(time * 23.0f + i * 1.7f)) * fsc;
            Vec3 p = v3_add(c->flame_a, v3_scale(d, t));
            p.y += (t * t * 1.2f + 0.3f * sinf(time * 11.0f + i)) * fsc;
            draw_scaled(g_fire, p, s, s * 0.85f, s);
        }
        if (g_smoke) { f32 rs = fmodf(time * 1.8f, 1.0f); draw_scaled(g_smoke, v3_add(c->flame_b, v3(0, 1.5f + rs * 3.0f, 0)), 1.4f + rs, 1.2f, 1.4f + rs); }
    }
    for (int q = 0; q < 8 && g_fire; q++) /* round 62: a soldier's flamethrower (shorter, the same blobs) */
        if (c->nf_t[q] > 0) {
            Vec3 d = v3_sub(c->nf_b[q], c->nf_a[q]);
            f32 k = MIN(1.0f, c->nf_t[q] / 0.12f);
            int thin = c->nf_w[q] < 1.0f, nb = thin ? 18 : 8; /* (a long thin one: more, smaller blobs) */
            for (int i = 0; i < nb; i++) {
                f32 t = fmodf((f32)i / (f32)nb + time * 2.6f, 1.0f), s = (0.4f + t * (thin ? 1.1f : 1.6f)) * (thin ? 0.62f : 1.0f) * k * (1.0f + 0.25f * sinf(time * 23.0f + i * 1.7f));
                Vec3 p = v3_add(c->nf_a[q], v3_scale(d, t));
                p.y += t * t * (thin ? 0.3f : 1.0f);
                draw_scaled(g_fire, p, s, s * 0.85f, s);
            }
        }
    for (int i = 0; i < MAX_PEDS; i++) { /* people on fire */
        const Ped *pd = &ps->p[i];
        if (!pd->active || pd->state == PED_DEAD || pd->state == PED_LIE || !g_fire) continue;
        if (!(pd->burning && pd->slimed_t > 0) && !(pd->fire_t > 0)) continue; /* (19-12: a dungeon boss on fire: fire_t) */
        f32 sc = pd->a.draw_scale > 0 ? pd->a.draw_scale : 1.0f;
        for (int k = 0; k < 3; k++) {
            f32 fl = (0.55f + 0.2f * sinf(time * 19.0f + k * 2.3f + i)) * sc;
            draw_scaled(g_fire, v3_add(pd->a.pos, v3(sinf(time * 7.0f + k * 2.1f) * 0.4f * sc, (1.4f + k * 1.3f) * sc, cosf(time * 6.0f + k) * 0.4f * sc)), fl, fl * 1.4f, fl);
        }
    }
    for (int q = 0; q < 6; q++) /* round 66: molotovs in the air (a little flame at the neck) and their pools of fire */
        if (c->molo[q].t > 0 && g_bottle) {
            Vec3 p = c->molo[q].p;
            f32 an = time * 9.0f + q, ca = cosf(an), sa = sinf(an);
            Mat4 m = {{ca, sa, 0, 0, -sa, ca, 0, 0, 0, 0, 1, 0, p.x, p.y, p.z, 1}};
            r_draw_model(g_bottle, &m);
            if (g_fire) draw_scaled(g_fire, v3_add(p, v3(-sa * 1.0f, ca * 1.0f, 0)), 0.35f, 0.45f, 0.35f);
        }
    for (int k = 0; k < 6 && g_fire; k++)
        if (c->mfire[k].t > 0) {
            f32 life = MIN(1.0f, c->mfire[k].t / 0.8f) * MIN(1.0f, (4.0f - c->mfire[k].t) * 6.0f + 0.3f);
            for (int j = 0; j < 7; j++) {
                f32 a = j * 0.9f + k, r = j ? 1.2f + 1.3f * (f32)(j % 3) / 2.0f : 0.0f;
                f32 fl = (0.9f + 0.35f * sinf(time * 17.0f + j * 2.3f)) * life;
                draw_scaled(g_fire, v3_add(c->mfire[k].p, v3(cosf(a) * r, 0.5f + 0.3f * sinf(time * 9.0f + j), sinf(a) * r)), fl, fl * 1.3f, fl);
            }
            atmos_glow(v3_add(c->mfire[k].p, v3(0, 1.2f, 0)), 3.0f * life, 0.9f);
        }
    for (int q = 0; q < 4 && g_blob; q++) /* slime in the air */
        if (c->blob[q].t > 0) draw_scaled(g_blob, c->blob[q].p, 0.9f, 0.9f, 0.9f);
    for (int k = 0; k < 8 && g_slime; k++) { /* the puddles (shrinking away at the end) */
        if (c->slime[k].t <= 0) continue;
        f32 r = SLIME_R * MIN(1.0f, c->slime[k].t / 2.0f);
        f32 dy = c->slime[k].depth > 0 ? c->slime[k].depth : 1.2f; /* (the sides: to under the lowest ground; the dome grows a little with it) */
        Mat4 m = {{r, r * c->slime[k].gx, 0, 0, 0, dy, 0, 0, 0, r * c->slime[k].gz, r, 0, c->slime[k].p.x, c->slime[k].p.y, c->slime[k].p.z, 1}};
        r_draw_model(g_slime, &m);
    }
    for (int k = 0; g_combat_world && k < g_combat_world->ngshop && k < MAX_GSHOP; k++) { /* 16-12: the gun shop's weapons, slowly turning */
        Vec3 p = g_combat_world->gshop_p[k], e = v3_sub(p, g_atmos_eye);
        if (v3_dot(e, e) > 90.0f * 90.0f) continue;
        int it = g_combat_world->gshop_wpn[k];
        if (it >= 100) { /* 20-12: the power-up shop - a power-up brick, turning */
            if (it - 100 >= PU_COUNT || !g_pu[it - 100]) continue;
            f32 a = time * 0.8f + k, cy = cosf(a) * 1.6f, sy = sinf(a) * 1.6f;
            Mat4 m = {{cy, 0, -sy, 0, 0, 1.6f, 0, 0, sy, 0, cy, 0, p.x, p.y + 0.15f * sinf(time * 2.0f + k), p.z, 1}};
            r_draw_model(it == 100 + PU_JET && jetpack_model() ? jetpack_model() : g_pu[it - 100], &m);
        } else draw_weapon_model(it, v3_add(p, v3(0, 0.15f * sinf(time * 2.0f + k), 0)), time * 0.8f + k);
    }
    for (int k = 0; g_combat_world && k < g_combat_world->nwspot && k < 16; k++) { /* the weapons at fixed spots, turning */
        if (c->wspot_wait[k] > 0 || world_planet_hides(g_combat_world, g_atmos_eye, g_combat_world->wspot[k].p)) continue;
        int kind = g_combat_world->wspot[k].kind;
        Vec3 p = v3_add(g_combat_world->wspot[k].p, v3(0, 1.4f + 0.3f * sinf(time * 2.5f), 0));
        if (kind == WSPOT_PISTOL || kind == WSPOT_PISTOL5) draw_pistol(p, time * 2.0f, 1.0f);
        else if (kind == WSPOT_BOW) {
            if (g_bow) {
                f32 a = time * 1.5f, sc = 1.6f, cs = cosf(a) * sc, sn = sinf(a) * sc;
                Mat4 m = {{cs, 0, -sn, 0, 0, sc, 0, 0, sn, 0, cs, 0, p.x, p.y, p.z, 1}};
                r_draw_model(g_bow, &m);
            }
        }
        else if (kind == WSPOT_SAW) {
            if (g_saw) {
                f32 a = time * 1.5f, sc = 1.2f, cs = cosf(a) * sc, sn = sinf(a) * sc;
                Mat4 m = {{cs, 0, -sn, 0, 0, sc, 0, 0, sn, 0, cs, 0, p.x, p.y, p.z, 1}};
                r_draw_model(g_saw, &m);
            }
        } else {
            const Model *gun = kind == WSPOT_MUSKET ? g_musket : kind == WSPOT_SLIME ? g_slimegun : kind == WSPOT_FLAME ? g_flamegun : g_freezegun;
            f32 a = time * 1.5f, sc = kind == WSPOT_MUSKET ? 1.3f : 1.6f, cs = cosf(a) * sc, sn = sinf(a) * sc;
            Mat4 m = {{cs, 0, -sn, 0, 0, sc, 0, 0, sn, 0, cs, 0, p.x, p.y, p.z, 1}};
            if (gun) r_draw_model(gun, &m);
        }
        combat_marker(v3_add(g_combat_world->wspot[k].p, v3(0, 1.5f, 0)), time);
    }
    if (on_foot && c->weapon == WPN_KNIFE && c->dead_t <= 0 && g_knife) {
        Vec3 h = actor_hand(hero);
        f32 cy = cosf(hero->yaw), sy = sinf(hero->yaw), pt = 1.0f - MAX(hero->punch, 0.6f), cp = cosf(pt), sp = sinf(pt);
        f32 s = hero->draw_scale > 0 ? hero->draw_scale : 1.0f;
        Vec3 fx = v3(cy * cp * s, -sp * s, -sy * cp * s), up = v3(cy * sp * s, cp * s, -sy * sp * s), sd = v3_scale(v3_cross(v3(cy * cp, -sp, -sy * cp), v3(cy * sp, cp, -sy * sp)), s);
        Mat4 m = {{fx.x, fx.y, fx.z, 0, up.x, up.y, up.z, 0, sd.x, sd.y, sd.z, 0, h.x, h.y, h.z, 1}};
        r_draw_model(g_knife, &m);
    }
    if (on_foot && c->weapon == WPN_PICK && c->dead_t <= 0 && g_pick) { /* 21-12: the pickaxe - swung down like the sword */
        Vec3 h = actor_hand(hero);
        f32 cy = cosf(hero->yaw), sy = sinf(hero->yaw), pt = -0.9f + 1.7f * hero->punch, cp = cosf(pt), sp = sinf(pt);
        f32 s = hero->draw_scale > 0 ? hero->draw_scale : 1.0f;
        Vec3 fx = v3(cy * cp * s, -sp * s, -sy * cp * s), up = v3(cy * sp * s, cp * s, -sy * sp * s), sd = v3_scale(v3_cross(v3(cy * cp, -sp, -sy * cp), v3(cy * sp, cp, -sy * sp)), s);
        Mat4 m = {{fx.x, fx.y, fx.z, 0, up.x, up.y, up.z, 0, sd.x, sd.y, sd.z, 0, h.x, h.y, h.z, 1}};
        r_draw_model(g_pick, &m);
    }
    if (on_foot && c->weapon == WPN_SAW && c->dead_t <= 0) draw_saw(hero);
    if (on_foot && c->dead_t <= 0 && c->weapon == WPN_BAZOOKA && g_bazooka) {
        Vec3 h = v3_add(actor_hand(hero), v3(0, 0.9f, 0));
        f32 cy = cosf(hero->yaw), sy = sinf(hero->yaw), s = hero->draw_scale > 0 ? hero->draw_scale : 1.0f;
        Mat4 m = {{cy * s, 0, -sy * s, 0, 0, s, 0, 0, sy * s, 0, cy * s, 0, h.x, h.y, h.z, 1}};
        r_draw_model(g_bazooka, &m);
    }
    if (on_foot && c->dead_t <= 0 && (c->weapon == WPN_BOW || c->weapon == WPN_MINIGUN)) {
        Vec3 h = actor_hand(hero);
        f32 cy = cosf(hero->yaw), sy = sinf(hero->yaw), s = hero->draw_scale > 0 ? hero->draw_scale : 1.0f;
        Mat4 m = {{cy * s, 0, -sy * s, 0, 0, s, 0, 0, sy * s, 0, cy * s, 0, h.x, h.y, h.z, 1}};
        r_draw_model(c->weapon == WPN_BOW ? g_bow : g_minigun, &m);
    }
    if (on_foot && c->dead_t <= 0 && c->power == PU_AMMO && g_ammobox) { /* the ammo crate on his back */
        f32 sc = hero->draw_scale > 0 ? hero->draw_scale : 1.0f, cy = cosf(hero->yaw), sy = sinf(hero->yaw);
        Vec3 f = v3(cy, 0, -sy), sd = v3_cross(f, v3(0, 1, 0));
        Vec3 p = v3_add(hero->pos, v3_add(v3(0, (hero->hip_height + 2.4f) * sc, 0), v3_scale(f, -1.35f * sc)));
        Mat4 m = {{f.x * sc, 0, f.z * sc, 0, 0, sc, 0, 0, sd.x * sc, 0, sd.z * sc, 0, p.x, p.y, p.z, 1}};
        r_draw_model(g_ammobox, &m);
    }
    if (on_foot && c->dead_t <= 0 && c->power == PU_SPEAKER && g_spkpack && g_spkcone) { /* round 72: the speaker on his back -
        * it hops a little and the cones pump out on every beat of the party song */
        f32 sc = hero->draw_scale > 0 ? hero->draw_scale : 1.0f, cy = cosf(hero->yaw), sy = sinf(hero->yaw);
        f32 fr = c->beat - floorf(c->beat), pulse = expf(-fr * 7.0f);
        Vec3 f = v3(cy, 0, -sy), sd = v3_cross(f, v3(0, 1, 0));
        Vec3 p = v3_add(hero->pos, v3_add(v3(0, (hero->hip_height + 2.5f + 0.12f * pulse) * sc, 0), v3_scale(f, -1.4f * sc)));
        Mat4 m = {{f.x * sc, 0, f.z * sc, 0, 0, sc, 0, 0, sd.x * sc, 0, sd.z * sc, 0, p.x, p.y, p.z, 1}};
        r_draw_model(g_spkpack, &m);
        for (int k = 0; k < 2; k++) {
            f32 cs = (k ? 0.55f : 1.0f) * sc, out = 1.0f + 1.6f * pulse, wide = 1.0f + 0.1f * pulse;
            Vec3 q = v3_add(p, v3_add(v3_scale(f, -0.55f * sc), v3(0, (k ? 0.82f : -0.4f) * sc, 0)));
            Mat4 mc = {{f.x * cs * out, 0, f.z * cs * out, 0, 0, cs * wide, 0, 0, sd.x * cs * wide, 0, sd.z * cs * wide, 0, q.x, q.y, q.z, 1}};
            r_draw_model(g_spkcone, &mc);
        }
    }
    Vec3 fxp = c->fx_sc > 0 ? c->fx_at : hero->pos; /* (in the car: round the car - never left behind on the road) */
    f32 fxs = c->fx_sc > 0 ? c->fx_sc : 1.0f;
    if (c->dead_t <= 0 && c->power == PU_JUMP && g_jring) { /* jump: glowing rings climbing up his legs, round and round */
        f32 sc = (hero->draw_scale > 0 ? hero->draw_scale : 1.0f) * fxs;
        for (int k = 0; k < 3; k++) {
            f32 ph = fmodf(time * 0.9f + k / 3.0f, 1.0f), y = 0.2f + ph * 2.6f * sc, s = (1.7f - ph * 0.5f) * sc / g_jring_r;
            f32 a = time * 4.0f + k, cs = cosf(a) * s, sn = sinf(a) * s;
            Mat4 m = {{cs, 0, -sn, 0, 0, s * 0.35f, 0, 0, sn, 0, cs, 0, fxp.x, fxp.y + y, fxp.z, 1}};
            r_draw_model(g_jring, &m);
        }
    }
    if (c->dead_t <= 0 && c->power == PU_SPEED && g_ring_blue) { /* blue rings whirling round his feet */
        f32 gs = c->fx_sc > 0 ? 1.0f : hero->draw_scale > 0 ? hero->draw_scale : 1.0f; /* (17-12: GIGA - his size) */
        f32 r1 = (2.2f + 0.4f * sinf(time * 20.0f)) * fxs * gs;
        draw_scaled(g_ring_blue, v3_add(fxp, v3(0, 0.8f * gs, 0)), r1, gs, r1);
        draw_scaled(g_ring_blue, v3_add(fxp, v3(0, 1.6f * gs, 0)), r1 * 0.7f, gs, r1 * 0.7f);
    }
    for (int k = 0; g_blood && k < ps->ncorpse; k++) { /* corpses keep their pools */
        Vec3 q = ps->corpse[k].a.pos;
        if (ps->corpse[k].t < 6.0f && q.y < -0.5f) continue; /* (a drowned one floating in the sea: no pool) */
        Mat4 m = {{2.8f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2.8f, 0, q.x, q.y + 0.66f, q.z, 1}};
        r_draw_model(g_blood, &m);
    }
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *pd = &ps->p[i];
        if (!pd->active) continue;
        if (pd->fade >= 0.3f) continue; /* (a see-through soldier: no weapon in front of the camera) */
        if (pd->armed == 1 && pd->state == PED_WALK) draw_pistol(actor_hand(&pd->a), pd->a.yaw, pd->a.aim);
        if (pd->armed == 4 && pd->state == PED_WALK) draw_gun(g_laser_gun, actor_hand(&pd->a), pd->a.yaw, pd->a.aim);
        if (pd->armed == 5 && pd->state == PED_WALK && g_minigun && pd->fade < 0.3f) { /* the ultra soldier: a minigun his size (hidden while he is see-through) */
            Vec3 h = actor_hand(&pd->a);
            f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw), s = pd->a.draw_scale > 0 ? pd->a.draw_scale : 1.0f;
            Mat4 m = {{cy * s, 0, -sy * s, 0, 0, s, 0, 0, sy * s, 0, cy * s, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_minigun, &m);
        }
        if (pd->armed == 3 && pd->state == PED_WALK && g_knife) { /* knife, point forward */
            Vec3 h = actor_hand(&pd->a);
            f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw), pt = (1.0f - MAX(pd->a.punch, 0.6f)) * 1.0f, cp = cosf(pt), sp = sinf(pt);
            Vec3 fx = v3(cy * cp, -sp, -sy * cp), up = v3(cy * sp, cp, -sy * sp), sd = v3_cross(fx, up);
            Mat4 m = {{fx.x, fx.y, fx.z, 0, up.x, up.y, up.z, 0, sd.x, sd.y, sd.z, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_knife, &m);
        }
        if (pd->armed == 13 && pd->state == PED_WALK && g_spear) { /* 21-12: the islanders' spear - swung like the sword, with a thrust */
            Vec3 h = actor_hand(&pd->a);
            f32 s = pd->a.draw_scale > 0 ? pd->a.draw_scale : 1.0f;
            f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw), pt = (1.0f - MAX(pd->a.punch, 0.6f)) * 0.5f, cp = cosf(pt), sp = sinf(pt);
            Vec3 fx = v3(cy * cp, -sp, -sy * cp), up = v3(cy * sp, cp, -sy * sp), sd = v3_cross(fx, up);
            f32 th = 0.9f + 1.2f * pd->a.punch; /* (the grip a third along: the point well out in front) */
            h = v3_add(h, v3_scale(fx, th * s));
            Mat4 m = {{fx.x * s, fx.y * s, fx.z * s, 0, up.x * s, up.y * s, up.z * s, 0, sd.x * s, sd.y * s, sd.z * s, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_spear, &m);
        }
        if (pd->shield && pd->shield < 5 && g_shield[pd->shield] && pd->armed != 5 && pd->armed != 7 && pd->state == PED_WALK) { /* (any one-handed weapon; frozen too) */
            /* 21-12: the shield in the left hand, facing forward and a little out */
            Vec3 h = actor_hand_s(&pd->a, 0);
            f32 s = pd->a.draw_scale > 0 ? pd->a.draw_scale : 1.0f, yw = pd->a.yaw + 0.35f;
            f32 cy = cosf(yw), sy = sinf(yw);
            h = v3_add(h, v3(cosf(pd->a.yaw) * 0.35f * s, 0.2f * s, -sinf(pd->a.yaw) * 0.35f * s));
            Mat4 m = {{cy * s, 0, -sy * s, 0, 0, s, 0, 0, sy * s, 0, cy * s, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_shield[pd->shield], &m);
        }
        if (pd->armed == 6 && pd->state == PED_WALK && pd->frozen_t <= 0) draw_saw(&pd->a);
        if (pd->armed == 12 && pd->state == PED_WALK && pd->hostile && g_bottle && pd->a.aim > 0.3f) { /* round 66: a molotov, about to be thrown */
            Vec3 h = actor_hand(&pd->a);
            Mat4 m = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, h.x, h.y - 0.2f, h.z, 1}};
            r_draw_model(g_bottle, &m);
            if (g_fire) draw_scaled(g_fire, v3_add(h, v3(0, 1.0f, 0)), 0.3f, 0.4f, 0.3f);
        } /* round 55h: an Ice Planet chainsaw */
        if (pd->armed == 7 && pd->state == PED_WALK && g_bazooka) { /* round 62: a designed soldier's special guns */
            Vec3 h = v3_add(actor_hand(&pd->a), v3(0, 0.9f, 0));
            f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw);
            Mat4 m = {{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_bazooka, &m);
        }
        if (pd->armed >= 8 && pd->armed <= 11 && pd->state == PED_WALK)
            draw_gun(pd->armed == 8 ? g_flamegun : pd->armed == 9 ? g_musket : pd->armed == 10 ? g_slimegun : g_freezegun, actor_hand(&pd->a), pd->a.yaw, pd->a.aim);
        if (pd->frozen_t > 0 && pd->state == PED_WALK && g_ice) { /* frozen solid (melting: lower and lower) */
            f32 k = MIN(1.0f, pd->frozen_t / ICE_MELT), wd = 1.0f;
            Mat4 m = {{wd, 0, 0, 0, 0, k, 0, 0, 0, 0, wd, 0, pd->a.pos.x, pd->a.pos.y - 0.1f, pd->a.pos.z, 1}};
            r_draw_model(g_ice, &m);
        }
        if (pd->bomber && pd->state == PED_WALK && g_tnt) { /* the dynamite belt round his waist */
            f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw), hy = pd->a.pos.y + BOMB_BELT_Y;
            Mat4 m = {{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, pd->a.pos.x, hy, pd->a.pos.z, 1}};
            r_draw_model(g_tnt, &m);
            if (pd->bomber == 2) { /* charging: the fuse is lit - sparks fizzing on the belt (a warning) */
                f32 fl = 0.6f + 0.4f * sinf(time * 37.0f + (f32)i);
                atmos_glow(v3(pd->a.pos.x + cy * 0.9f, hy + 0.9f + 0.25f * sinf(time * 23.0f), pd->a.pos.z - sy * 0.9f), 1.1f * fl, 1.0f);
            }
        }
        if (pd->armed == 2 && pd->state == PED_WALK && g_bow) { /* bow held out in front */
            Vec3 h = actor_hand(&pd->a);
            f32 cy = cosf(pd->a.yaw), sy = sinf(pd->a.yaw);
            Mat4 m = {{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, h.x, h.y, h.z, 1}};
            r_draw_model(g_bow, &m);
        }
        if (pd->state == PED_DEAD && g_blood && !pd->drowned) { /* the pool spreads over a few seconds (not in the sea) */
            f32 age = 60.0f - pd->dead_t, r = 2.8f * MIN(1.0f, 0.3f + age / 4.0f);
            Mat4 m = {{r, 0, 0, 0, 0, 1, 0, 0, 0, 0, r, 0, pd->a.pos.x, pd->a.pos.y + 0.66f, pd->a.pos.z, 1}};
            r_draw_model(g_blood, &m);
        }
    }
    for (int i = 0; i < c->ntr && g_tracer; i++) {
        if (c->tr[i].t <= 0) continue;
        if (c->tr[i].arrow == 1) { /* the arrow flies along the line */
            if (!g_arrow) continue;
            Vec3 d = v3_sub(c->tr[i].b, c->tr[i].a), f = v3_norm(d);
            Vec3 p = v3_add(c->tr[i].a, v3_scale(d, 1.0f - c->tr[i].t / ARROW_TIME));
            Vec3 u = v3_cross(f, v3(0, 1, 0));
            if (v3_len(u) < 1e-3f) u = v3(1, 0, 0);
            u = v3_norm(u);
            Vec3 v = v3_cross(u, f);
            Mat4 m = {{f.x, f.y, f.z, 0, v.x, v.y, v.z, 0, u.x, u.y, u.z, 0, p.x, p.y, p.z, 1}};
            r_draw_model(g_arrow, &m);
            continue;
        }
        Vec3 d = v3_sub(c->tr[i].b, c->tr[i].a);
        f32 l = v3_len(d);
        if (l < 0.1f) continue;
        Vec3 u = v3_cross(d, v3(0, 1, 0));
        if (v3_len(u) < 1e-3f) u = v3(1, 0, 0);
        u = v3_scale(v3_norm(u), 0.12f);
        Vec3 v = v3_scale(v3_norm(v3_cross(u, d)), 0.12f);
        if (c->tr[i].arrow == 2 && g_laser_beam) { /* a laser: thicker, green */
            u = v3_scale(u, 2.6f);
            v = v3_scale(v, 2.6f);
        }
        Mat4 m = {{d.x, d.y, d.z, 0, v.x, v.y, v.z, 0, u.x, u.y, u.z, 0, c->tr[i].a.x, c->tr[i].a.y, c->tr[i].a.z, 1}};
        r_draw_model(c->tr[i].arrow == 2 && g_laser_beam ? g_laser_beam : g_tracer, &m);
    }
}

void combat_powerups_init(Combat *c, const World *w) {
    c->npu = 0;
    c->power = PU_NONE;
    if (!w->nwalk) return;
    u32 r = 4242;
    (void)r;
    /* only at special places - tower tops, the cave, the ships' bows, the nest, the castle walls, the volcano:
     * something to find when exploring (none lying along the roads) */
    for (int s = 0; s < w->npu_spot && c->npu < 44; s++) {
        int k = c->npu++;
        c->pu[k].p = w->pu_spot[s];
        c->pu[k].type = w->pu_type[s] ? w->pu_type[s] : k_pu_mix[(s * 3) % PU_MIX];
        c->pu[k].wait = 0;
        c->pu[k].fixed = 1;
    }
}

int combat_powerups(Combat *c, const World *w, Vec3 p, Actor *hero, Car *car, f32 dt) {
    int got = 0;
    static int next_mix = 1;
    for (int k = 0; k < c->npu; k++) {
        if (c->pu[k].wait > 0) { /* gone: comes back somewhere else */
            c->pu[k].wait -= dt;
            if (c->pu[k].wait <= 0 && c->pu[k].fixed) { /* a fixed spot comes back as the next kind in the mix (the same spot
                                                         * always giving the jump was why he found it 5 times and never ammo) */
                int t = k_pu_mix[next_mix++ % PU_MIX];
                if (t == c->pu[k].type) t = k_pu_mix[next_mix++ % PU_MIX];
                for (int s = 0; s < w->npu_spot; s++) /* (round 69: a spot with its own kind keeps it) */
                    if (w->pu_type[s] && v3_len(v3_sub(w->pu_spot[s], c->pu[k].p)) < 0.1f) t = w->pu_type[s];
                c->pu[k].type = t;
            }
            if (c->pu[k].wait <= 0 && w->nwalk && !c->pu[k].fixed) {
                u32 r = (u32)(k * 2654435761u) ^ (u32)(c->power_t * 1000.0f) ^ (u32)(p.x * 7.0f);
                c->pu[k].p = w->walk[r % (u32)w->nwalk];
            }
            continue;
        }
        Vec3 d = v3_sub(c->pu[k].p, p);
        if (d.x * d.x + d.z * d.z > 4.5f * 4.5f || fabsf(d.y) > 5.0f) continue;
        int ty = c->pu[k].type; /* kept in the bag: chosen with ` (PC) / - (Wii) / d-pad up/down (GC) */
        c->pu_have[ty]++;
        c->pu[k].wait = c->pu[k].fixed ? 120.0f : 25.0f;
        char m[160];
        snprintf(m, sizeof m, T("[STAR] %s PICKED UP"), lang_tr(k_pu_name[ty]));
        message(c, m);
        got = 1;
    }
    /* power-ups last until another one is picked up */
    if (c->power && !c->pu_have[c->power]) c->power = PU_NONE;
    hero->jump_mul = c->power == PU_JUMP ? 3.87f : 0.0f; /* 15x as high: v * sqrt(15) */
    hero->speed_mul = (c->power == PU_SPEED ? 2.0f : 1.0f) * (1.0f + 1.5f * gym_speed()); /* (18-12: up to 2.5 x from the treadmill - one set ~1.75 x) */
    car->jump_boost = c->power == PU_JUMP ? 3.46f : 0.0f; /* (22-12: the car 20 % lower than him - v * sqrt(0.8)) */
    car->boost = c->power == PU_SPEED ? 2.0f : 0.0f;
    car->scale = c->power == PU_GIANT ? 1.6f : 0.0f;
    { /* double health: switched on = twice the health (Redbeard and the car), switched off = back to normal */
        static int was;
        int on = c->power == PU_METAL;
        /* (the same share of a twice as big bar - switching it on and off again is no free healing) */
        if (on && !was) { c->hp *= 2.0f; c->car_hp *= 2.0f; }
        if (!on && was) { c->hp *= 0.5f; c->car_hp *= 0.5f; }
        was = on;
    }
    return got;
}

/* 16-12: the gun shop - the display Redbeard stands at (-1), what it is, buying it */
int combat_gunshop_near(const World *w, Vec3 p) {
    int best = -1;
    f32 bd = 4.0f * 4.0f; /* (the weapon stands 1.3 in on the table: he reaches it from the table's edge) */
    for (int i = 0; i < w->ngshop && i < MAX_GSHOP; i++) {
        Vec3 d = v3_sub(w->gshop_p[i], p);
        f32 dd = d.x * d.x + d.z * d.z;
        if (dd < bd && fabsf(d.y) < 6.0f) bd = dd, best = i;
        if (best < 0 && w->gshop_wpn[i] == 100 + PU_JET) { /* the only thing in its shop: wide round it, and at the counter */
            Vec3 e = v3_sub(w->jet_desk, p);
            if ((dd < 8.0f * 8.0f && fabsf(d.y) < 7.0f) || (e.x * e.x + e.z * e.z < 7.3f * 7.3f && fabsf(e.y) < 6.0f)) return i;
        }
    }
    return best;
}
const char *combat_wpn_name(int wpn) {
    if (wpn >= 100) return wpn - 100 < PU_COUNT ? k_pu_name[wpn - 100] : ""; /* (20-12: the power-up shop's items) */
    return wpn > 0 && wpn < WPN_COUNT ? k_wpn[wpn].name : "";
}
int combat_gunshop_have(const Combat *c, const World *w, int i) { /* 21-12: a power-up in the shop he has already */
    return i >= 0 && i < w->ngshop && w->gshop_wpn[i] >= 100 && w->gshop_wpn[i] - 100 < PU_COUNT && c->pu_have[w->gshop_wpn[i] - 100] > 0;
}
int combat_gunshop_buy(Combat *c, const World *w, int i) {
    if (i < 0 || i >= w->ngshop) return 0;
    int wpn = w->gshop_wpn[i], price = w->gshop_price[i];
    if (wpn >= 100) { /* 20-12: the power-up shop - one more in the bag, and it is on */
        int t = wpn - 100;
        if (t <= PU_NONE || t >= PU_COUNT) return 0;
        if (c->pu_have[t] > 0) { /* 21-12: one you have already can't be bought again - it is just switched on */
            c->power = t;
            message(c, "[OK] YOU ALREADY HAVE IT");
            return 0;
        }
        if (c->gold < price) { message(c, "[GOLD][X] NOT ENOUGH GOLD"); return 0; }
        c->gold -= price;
        c->pu_have[t]++;
        c->power = t;
        char m[160];
        snprintf(m, sizeof m, T("[STAR] %s BOUGHT"), lang_tr(k_pu_name[t]));
        message(c, m);
        return 1;
    }
    return buy_weapon(c, wpn, price);
}

int combat_near_chest(const Combat *c, const World *w, Vec3 p) {
    for (int i = 0; i < w->nchests && i < MAX_CHESTS; i++) {
        Vec3 d = v3_sub(w->chests[i], p);
        if (!c->chest_taken[i] && d.x * d.x + d.z * d.z < 5.0f * 5.0f && fabsf(d.y) < 4.0f) return i;
    }
    return -1;
}

const Model *combat_chest_model(void) { return g_chest; }
void combat_take_chest(Combat *c, int i) { /* 22-12: its sum was right (safe.c gives the gold) */
    if (i < 0 || i >= MAX_CHESTS) return;
    c->chest_taken[i] = 1;
    c->chest_wait[i] = SAFE_BACK;
}
int combat_near_mini(const Combat *c, Vec3 p) {
    for (int k = 0; k < 2; k++) {
        Vec3 d = v3_sub(c->mini[k].p, p);
        if (c->mini[k].life > 0 && d.x * d.x + d.z * d.z < 5.0f * 5.0f && fabsf(d.y) < 4.0f) return k;
    }
    return -1;
}
void combat_take_mini(Combat *c, int k) { if (k >= 0 && k < 2) c->mini[k].life = 0; }

/* rare little money safes: now and then one appears on a footpath far from Redbeard (out of sight) and
 * stays for a while; {X} by it and a sum opens it (safe.c). Rare on purpose. */
static void mini_chests(Combat *c, const World *w, Vec3 at, f32 dt) {
    static u32 r = 12345;
    c->mini_wait -= dt;
    for (int k = 0; k < 2; k++) {
        if (c->mini[k].life <= 0) {
            if (c->mini_wait > 0 || !w->nwalk) continue;
            for (int t = 0; t < 20; t++) {
                r = r * 1664525u + 1013904223u;
                Vec3 q = w->walk[(r >> 8) % (u32)w->nwalk], d = v3_sub(q, at);
                f32 dd = d.x * d.x + d.z * d.z;
                if (dd < 140.0f * 140.0f || dd > 420.0f * 420.0f) continue;
                Vec3 cp = v3_add(q, v3((f32)((r >> 4) & 7) - 3.5f, 0, (f32)((r >> 12) & 7) - 3.5f));
                Vec3 s = v3_add(cp, v3(0, 2.4f, 0)), pn;
                if (world_push_sphere(w, &s, 2.1f, 0.5f, &pn)) { /* (round 40: one stood in a fence) - on the path itself, or another spot */
                    cp = q;
                    s = v3_add(cp, v3(0, 2.4f, 0));
                    if (world_push_sphere(w, &s, 2.1f, 0.5f, &pn)) continue;
                }
                GroundHit g;
                if (world_ground(w, cp.x, cp.z, cp.y + 2.0f, &g)) cp.y = g.y;
                c->mini[k].p = cp;
                c->mini[k].life = 420.0f;
                c->mini_wait = 240.0f + (f32)((r >> 16) & 255); /* the next one in 4-8 minutes */
                break;
            }
            continue;
        }
        c->mini[k].life -= dt; /* (22-12: a money safe now - {X} and a sum, safe.c) */
        (void)at;
    }
}

static void chests_update(Combat *c, const World *w, Vec3 p, f32 dt) { /* 22-12: the safes fill up again after SAFE_BACK (20 min) -
                                                                         * the door shuts when he is not standing right by it */
    for (int i = 0; i < w->nchests && i < MAX_CHESTS; i++) {
        Vec3 d = v3_sub(w->chests[i], p);
        if (c->chest_taken[i] && (c->chest_wait[i] -= dt) <= 0 && d.x * d.x + d.z * d.z > 40.0f * 40.0f) c->chest_taken[i] = 0;
    }
}

typedef char pu_have_fits[PU_COUNT <= (int)(sizeof ((Combat *)0)->pu_have / sizeof(int)) ? 1 : -1];
static f32 power_turn(int p) { return p == PU_SLOW ? SLOW_ON : p == PU_TORNADO ? TORNADO_ON : 0.0f; }
void combat_power_tick(Combat *c, f32 dt) {
    if (c->power != c->pu_last) c->pu_last = c->power, c->pu_t = 0;
    else c->pu_t += dt;
}
int combat_power_on(const Combat *c) {
    f32 n = power_turn(c->power);
    return n <= 0 || fmodf(c->pu_t, 2.0f * n) < n;
}

void combat_power_cycle(Combat *c, int dir) {
    int p = c->power;
    for (int k = 0; k < PU_COUNT; k++) {
        p = (p + (dir < 0 ? PU_COUNT - 1 : 1)) % PU_COUNT;
        if (p == PU_NONE || c->pu_have[p]) break;
    }
    c->power = p;
    message(c, p ? k_pu_name[p] : "NO POWER-UP");
}

static int g_markers_off;
void combat_markers(int on) { g_markers_off = !on; }
int combat_markers_on(void) { return !g_markers_off; }
void combat_marker(Vec3 p, f32 time) { combat_marker_big(p, time, 1.0f); }
void combat_marker_big(Vec3 p, f32 time, f32 k) { /* 20-12: k times as big (the race's start) */
    if (!g_marker || g_markers_off) return;
    f32 cy = cosf(time * 2.5f) * k, sy = sinf(time * 2.5f) * k, y = p.y + 7.5f + 0.6f * k * sinf(time * 4.0f);
    Mat4 m = {{cy, 0, -sy, 0, 0, k, 0, 0, sy, 0, cy, 0, p.x, y, p.z, 1}};
    r_draw_model(g_marker, &m);
}

void combat_hud(Combat *c, int sw, int sh, f32 sc, int on_foot) {
    /* health: a red bar top right */
    f32 bw = 70 * sc, bh = 6 * sc, x = sw - bw - 8 * sc, y = 8 * sc;
    char buf[128];
    int any = 0;
    if (c->shop_open) goto gold; /* a shop's menu: only the gold stays (the rest covered the menu on the small screens) */
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000a0);
    f32 base = combat_base_hp(c);
    u32 col = c->hurt_t > 0 ? 0xffffffff : c->hp < base * 0.3f ? 0xff3030ff : 0xd02020ff;
    r_quad2d(x, y, bw * MIN(c->hp, base) / base, bh, 0, 0, 0, 0, 0, col);
    if (c->hp > base) r_quad2d(x, y + bh * 0.25f, bw * (c->hp - base) / base, bh * 0.5f, 0, 0, 0, 0, 0, 0xe8ecf4ff); /* double health: silver */
    icon_draw(icon_find("HEART", 5), x - 13 * sc, y - 2 * sc, sc); /* (a heart, not a "+") */
    /* weapon: bottom left above the coordinates */
    int wh = HAVE(c, c->weapon) ? c->weapon : WPN_FIST;
    snprintf(buf, sizeof buf, lang_tr(k_wpn[wh].hud), c->amm[wh]);
    f32 wy = sh - 26 * sc;
    r_quad2d(6 * sc, wy - 3 * sc, icon_text_width(buf, sc) + 8 * sc, 13 * sc, 0, 0, 0, 0, 0, 0x00000080);
    icon_text_draw(buf, 10 * sc, wy, sc, on_foot ? 0xffe040ff : 0xa0a0a0ff);
    for (int k = 1; k < WPN_COUNT; k++) any |= c->amm[k] > 0;
    if (any && on_foot) { char t[160]; key_text(t, sizeof t, "{WPN}: SWITCH"); font_draw_shadow(t, 18 * sc + icon_text_width(buf, sc), wy, sc * 0.75f, 0xc0c0c0ff); }
gold:
    { /* gold: a coin and the count under the health bar */
        f32 gy = y + bh + 5 * sc;
        r_quad2d(x - 10 * sc, gy, 7 * sc, 7 * sc, 0, 0, 0, 0, 0, 0xb89020ff);
        r_quad2d(x - 9 * sc, gy + sc, 5 * sc, 5 * sc, 0, 0, 0, 0, 0, 0xF2CD37ff);
        snprintf(buf, sizeof buf, T("%d GOLD"), c->gold);
        font_draw_shadow(buf, x, gy, sc, 0xF2CD37ff);
    }
    if (c->shop_open) goto menu;
    if (c->armor > 0) { /* 16-12: the armour's health - silver, under the gold (under the car's when he drives) */
        f32 ay = y + bh + (on_foot ? 16 : 27) * sc;
        r_quad2d(x - sc, ay - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000a0);
        r_quad2d(x, ay, bw * CLAMP(c->armor / ARMOR_HP, 0.0f, 1.0f), bh, 0, 0, 0, 0, 0, c->armor_hurt_t > 0 ? 0xffffffff : 0xb8c4d4ff);
        r_quad2d(x, ay, bw * CLAMP(c->armor / ARMOR_HP, 0.0f, 1.0f), bh * 0.35f, 0, 0, 0, 0, 0, 0xffffff60);
        icon_draw(icon_find("ARMOR", 5), x - 13 * sc, ay - 2 * sc, sc);
    }
    if (!on_foot) { /* the car's health under the gold */
        f32 cy = y + bh + 16 * sc;
        r_quad2d(x - sc, cy - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000a0);
        f32 cmx = c->car_max > 0 ? c->car_max : CAR_HP;
        r_quad2d(x, cy, bw * CLAMP(c->car_hp, 0.0f, cmx) / cmx, bh, 0, 0, 0, 0, 0, c->car_hurt_t > 0 ? 0xffffffff : 0xe08020ff);
        if (c->car_hp > cmx) r_quad2d(x, cy + bh * 0.25f, bw * (c->car_hp - cmx) / cmx, bh * 0.5f, 0, 0, 0, 0, 0, 0xe8ecf4ff);
        icon_draw(icon_find("CAR", 3), x - 13 * sc, cy - 2 * sc, sc); /* the car's health */
    }
    { /* power-ups collected: a coloured brick each, the active one framed, its name in the middle */
        static const u32 pc[PU_COUNT] = {0, 0xff5050ff, 0x70a0ffff, 0xffe040ff, 0xe0e8ffff, 0x60e070ff, 0xff70d0ff, 0x70f0ffff, 0xb090ffff, 0xffa040ff};
        f32 px = sw * 0.5f - (PU_COUNT - 1) * 0.5f * 13 * sc, py = 6 * sc;
        int any = 0;
        for (int k = 1; k < PU_COUNT; k++) {
            f32 x0 = px + (k - 1) * 13 * sc;
            if (c->power == k) r_quad2d(x0 - 1.5f * sc, py - 1.5f * sc, 12 * sc, 9 * sc, 0, 0, 0, 0, 0, 0xffffffff);
            if (c->power == k && power_turn(k) > 0) { /* it works by turns: a bar runs out under it, then fills up again (grey) */
                f32 n = power_turn(k), t = fmodf(c->pu_t, 2.0f * n) / n;
                r_quad2d(x0 - 1.5f * sc, py + 7.8f * sc, 12 * sc, 2.2f * sc, 0, 0, 0, 0, 0, 0x000000c0);
                r_quad2d(x0 - 1.5f * sc, py + 7.8f * sc, 12 * sc * (t < 1.0f ? 1.0f - t : t - 1.0f), 2.2f * sc, 0, 0, 0, 0, 0, t < 1.0f ? pc[k] : 0x909090ff);
            }
            r_quad2d(x0, py, 9 * sc, 6 * sc, 0, 0, 0, 0, 0, c->pu_have[k] ? pc[k] : 0x40404080);
            any |= c->pu_have[k];
        }
        if (any) {
            char kt[160];
            key_text(kt, sizeof kt, "NO POWER-UP  ({PU} SWITCHES)");
            const char *nm = c->power ? k_pu_name[c->power] : kt;
            font_draw_shadow(nm, (sw - font_width(nm, sc * 0.8f)) * 0.5f, py + 9 * sc, sc * 0.8f, c->power ? pc[c->power] : 0xc0c0c0ff);
        }
    }
menu:;
    f32 msg_y = sh * 0.3f;
    if (c->shop_open) { /* the seller's menu: a little picture in front of every line (children can't all read) */
        f32 lh = 15 * sc, mw = 200 * sc, mh = (24 + MIN(shop_n(c), SHOP_ROWS) * 15) * sc, mx = (sw - mw) * 0.5f, my = sh * 0.2f, namew = 0;
        for (int i = 0; i < shop_n(c); i++) namew = MAX(namew, font_width(item_name(shop_item(c, i)), sc)); /* (21-12: the prices in a column
            * after the longest name - "%-19s" counted bytes, a Chinese character is 3) */
        for (int i = 0; i < shop_n(c); i++) { /* as wide as the longest line */
            char line[160];
            snprintf(line, sizeof line, T("%d GOLD"), item_price(c, shop_item(c, i)));
            mw = MAX(mw, namew + 8 * sc + font_width(line, sc) + 26 * sc);
        }
        mx = (sw - mw) * 0.5f;
        r_quad2d(mx - 2 * sc, my - 2 * sc, mw + 4 * sc, mh + 4 * sc, 0, 0, 0, 0, 0, 0xF2CD37a0);
        r_quad2d(mx, my, mw, mh, 0, 0, 0, 0, 0, 0x101010e0);
        { char t[160]; key_text(t, sizeof t, c->shop_kind == 4 ? "OCTAN  ({UPDOWN} + {X}, {Y} CLOSES)" : c->shop_kind == 5 ? "PAINTER  ({UPDOWN} + {X}, {Y} CLOSES)" : c->shop_kind == 6 ? "ICE PLANET  ({UPDOWN} + {X}, {Y} CLOSES)" : c->shop_kind == 12 ? "WIND SHOP  ({UPDOWN} + {X}, {Y} CLOSES)" : c->shop_kind == 10 ? "CLOCKMAKER  ({UPDOWN} + {X}, {Y} CLOSES)" : "SELLER  ({UPDOWN} + {X}, {Y} CLOSES)"); font_draw_shadow(t, mx + 6 * sc, my + 5 * sc, sc, 0xF2CD37ff); }
        int first = CLAMP(c->shop_sel - SHOP_ROWS / 2, 0, MAX(0, shop_n(c) - SHOP_ROWS)), last = MIN(shop_n(c), first + SHOP_ROWS);
        if (first > 0) icon_draw(icon_find("UP", 2), mx + mw - 13 * sc, my + 18 * sc, sc); /* (more above / below) */
        if (last < shop_n(c)) icon_draw(icon_find("DOWN", 4), mx + mw - 13 * sc, my + mh - 14 * sc, sc);
        for (int i = first; i < last; i++) {
            char line[64];
            int it = shop_item(c, i);
            f32 ly = my + 19 * sc + (i - first) * lh;
            if (i == c->shop_sel % shop_n(c)) r_quad2d(mx + 3 * sc, ly - 2 * sc, mw - 6 * sc, lh - 1 * sc, 0, 0, 0, 0, 0, 0xffffff30);
            shop_icon(it, mx + 6 * sc, ly - 1 * sc, sc);
            u32 lc = i == c->shop_sel ? 0xffffffff : (c->gold >= item_price(c, it) ? 0xc0c0c0ff : 0x808080ff);
            font_draw_shadow(item_name(it), mx + 20 * sc, ly + 1 * sc, sc, lc);
            if (item_price(c, it)) {
                snprintf(line, sizeof line, T("%d GOLD"), item_price(c, it));
                font_draw_shadow(line, mx + 20 * sc + namew + 8 * sc, ly + 1 * sc, sc, lc);
            }
        }
        msg_y = my + mh + 8 * sc; /* messages go under the menu, not over it */
    }
    if (c->hurt_t > 0) /* red flash when hit */
        r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, 0xc0000000u | (u32)(c->hurt_t / 0.35f * 90.0f));
    if (c->msg_t > 0) { /* on a dark band so it can be read over anything */
#ifdef __3DS__
        f32 ms = sc * 0.9f; /* (the small screen: the messages were far too big) */
#else
        f32 ms = sc * 1.05f;
#endif
        f32 mw = icon_text_width(c->msg, ms);
        if (mw > sw * 0.94f) ms *= sw * 0.94f / mw, mw = icon_text_width(c->msg, ms); /* (fits a 4:3 Wii / 3DS screen) */
        r_quad2d((sw - mw) * 0.5f - 6 * sc, msg_y - 3 * sc, mw + 12 * sc, 7.5f * ms + 6 * sc, 0, 0, 0, 0, 0, 0x00000050);
        icon_text_draw(c->msg, (sw - mw) * 0.5f, msg_y, ms, 0xffffffc0);
    }
}
