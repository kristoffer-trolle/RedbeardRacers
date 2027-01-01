/* The Brickosaurus (see kaiju.h) */
#include "kaiju.h"
#include "kaijufoe.h"
#include "kaijudung.h"
#include "atmos.h"
#include "dragon.h"
#include "giga.h"
#include "housefire.h"
#include "icons.h"
#include "lang.h"
#include "police.h"
#include "../asset/arttex.h"
#include "../asset/shapes.h"
#include "../platform/platform.h"
#include "../render/render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { K_OFF, K_SEA, K_WADE, K_WALK, K_DYING };
enum { A_NONE, A_ROAR, A_FIRE, A_PED, A_SPIT, A_CAR, A_STAMP, A_TAIL, A_SQUAT, NACTS };
static const f32 k_act_t[NACTS] = {0, 2.8f, 4.0f, 2.6f, 4.4f, 2.8f, 2.0f, 2.2f, 4.6f};

#define SC 1.65f         /* the model's size: it fills the road and both pavements */
#define HIP 17.0f        /* the legs' length (in the model) */
#define TALL (44.0f * SC)
#define SUNK (21.0f * SC)       /* so much of it is under the water */
#define SWING 0.42f      /* the legs' swing (radians) */
#define STEP_W 2.5f      /* the walk's speed (radians a second; half a turn a step) ... */
#define STEP_RUN 3.1f    /* ... after somebody: he gets away from it at a run, not at a walk */
#define TURN 1.15f       /* turns so fast (radians a second) */
#define FOOT_R 11.0f      /* under its foot */
#define STAMP_R 40.0f
#define TAIL_R 50.0f
#define SEE_R 140.0f      /* it sees Redbeard this far off ... */
#define HUNT_T 24.0f     /* ... goes after him so long, and then minds its own business for a while */
#define BORED_T 7.0f
#define WAKE_R 125.0f    /* he comes this near it: swimming, flying, over the water */
#define FLY_UP 120.0f     /* the dragon, a helicopter: it sees and fights them so high over its feet */
#define FLY_R 90.0f       /* its fire's reach up in the air */
#define AIR_AIM 9.0f      /* its fire after somebody in the air: so slowly (units a second) ... */
#define AIR_OFF 26.0f     /* ... and so far beside him it starts */
#define SQUAT 0.62f       /* its legs, down on its haunches */
#define FLASH_T 0.35f     /* struck: it flashes so long */
#define ROCKET 180        /* the bazooka: the best weapon against it */
#define LOD_NEAR 130.0f   /* teeth, claws, scales */
#define LOD_FAR 330.0f   /* one stiff, simple shape */
#ifdef __3DS__
#define LEVELS 1         /* moving models: 1 the middle one, 2 the one with teeth and scales too (memory) */
#define SIDES(d) 5
#else
#define LEVELS 2
#define SIDES(d) ((d) ? 5 + (d) * 2 : 5)
#endif

enum { P_BODY, P_HEAD, P_JAW, P_ARM_L, P_ARM_R, P_LEG, P_TAIL0, P_TAIL1, P_TAIL2, NPARTS };

#define GREEN 0x3C6B40
#define DARK 0x2A4C30
#define SAND 0xB8A070
#define RED 0x8E3A28
#define BONE 0xD8D0B4

static struct {
    Model *part[LEVELS][NPARTS], *far;
    Sound *roar[2];
    int been, ramp, last[2]; /* it has been in the middle of the town; so many things yet before the next long walk; the last two */
    int focus, goal_on; /* 1: only Redbeard, 2: only those who shoot at it (they hurt it badly); goal: by road to them */
    Vec3 goal;
    Vec3 prey; /* what it walks up to while it lays about it */
    f32 prey_t, hate, hate_n, focus_t, focus_no, ramp_t; /* how much he / the others hurt it lately */
    f32 calm; /* so long it only walks: no fighting, no looking round */
    int at_house, at_foe, at_air, st, act, hp, foot, lane, prev, ped, car, did, last_shot, flying, blast_n;
    double clock, next, came, relief; /* (relief: when it squats down next) */
    Vec3 home, pos, aim, thrown_at;
    f32 yaw, ph, t, go, hunt, bored, cool, hurt_t, sweep, sink, stuck, wait, fear_t, head, melee, flying_t, wave, scald, grumble, foe_t, foe_no, npc_dmg;
    int by_him; /* Redbeard has hit it: that wakes it out at sea */
    int foe; /* the one who shot at it last (a figure), -1 */
    Mat4 m[NPARTS + 1]; /* (the second leg last) */
    int posed;
} K;

/* ---- the shapes: every part round its own joint, x ahead ---- */
#define MID_R 85.0f       /* the very middle: there it goes first, without stopping much */
#define TOWN_R 230.0f     /* the town: round the middle of the bank, the DJ club and the burger bar */
#define TOWN_PULL 0.85f   /* so often it takes the way there */
#define MAX_WAY 4096
#define WAY_NONE 0xffff   /* no road for it (a tunnel) */
#define WAY_FAR 0xfffe    /* no way from here to the town */
static u16 g_way[MAX_WAY];
static int g_way_done;
static int g_nway;        /* 0: not worked out */
static Vec3 at3(Vec3 o, f32 x, f32 y, f32 z) { return v3(o.x + x, o.y + y, o.z + z); }

static void plate(MeshBuilder *mb, Vec3 o, f32 x, f32 y, f32 z, f32 s, f32 lean) { /* a slanted back plate, like a slope brick */
    f32 c = cosf(lean), n = sinf(lean), q[4][2] = {{-0.55f, -0.25f}, {0.6f, -0.25f}, {0.12f, 1.1f}, {-0.3f, 0.95f}};
    for (int i = 0; i < 4; i++) {
        f32 a = q[i][0] * s, b = q[i][1] * s;
        q[i][0] = o.x + x + a * c - b * n, q[i][1] = o.y + y + a * n + b * c;
    }
    sh_prof(mb, (const f32(*)[2])q, 4, o.z + z - s * 0.13f, o.z + z + s * 0.13f, RED, 0);
}
/* one unbroken tube through m points (x, y, radius) in the plane z = 0: neighbours share their ring, so no seams open where it bends */
static void tube(MeshBuilder *mb, Vec3 o, const f32 (*c)[3], int m, int n, u32 rgb, u32 rgb2) {
    for (int i = 0; i + 1 < m; i++)
        for (int k = 0; k < n; k++) {
            Vec3 q[4];
            f32 a[2] = {6.2831853f * (f32)k / (f32)n, 6.2831853f * (f32)(k + 1) / (f32)n};
            for (int e = 0; e < 4; e++) {
                int j = i + (e == 1 || e == 2), lo = MAX(j - 1, 0), hi = MIN(j + 1, m - 1);
                f32 g = a[e >> 1];
                Vec3 t = v3_norm(v3(c[hi][0] - c[lo][0], c[hi][1] - c[lo][1], 0)); /* (across: t turned a quarter) */
                q[e] = at3(o, c[j][0] + t.y * cosf(g) * c[j][2], c[j][1] - t.x * cosf(g) * c[j][2], -sinf(g) * c[j][2]);
            }
            mb_quad(mb, q[0], q[1], q[2], q[3], i & 1 ? rgb2 : rgb, 0.8f + 0.06f * cosf((a[0] + a[1]) * 0.5f));
        }
}
static void body(MeshBuilder *mb, Vec3 o, int d) {
    int n = d ? SIDES(d) + 1 : 5;
    static const f32 c[6][3] = {{-2.0f, -3.5f, 5.4f}, {-0.6f, 1.0f, 7.4f}, {1.2f, 6.5f, 7.2f}, {3.0f, 12.5f, 6.0f}, {5.2f, 17.0f, 4.3f}, {7.6f, 21.5f, 3.4f}};
    f32 back[6][3], belly[6][3];
    int m = 0;
    for (int i = 0; i < 6; i++) {
        if (!d && i == 1) continue;
        memcpy(back[m], c[i], sizeof back[m]);
        belly[m][0] = c[i][0] + c[i][2] * 0.42f, belly[m][1] = c[i][1] - 0.3f, belly[m][2] = c[i][2] * 0.72f, m++;
    }
    tube(mb, o, (const f32(*)[3])back, m, n, GREEN, d > 1 ? 0x376339 : GREEN);
    if (d) tube(mb, o, (const f32(*)[3])belly, m, n, SAND, SAND);
    if (d > 1) for (int i = 1; i < 5; i++) /* its folds */
        for (int k = 0; k < 2; k++) {
            f32 u = k * 0.5f, x = c[i][0] + (c[i + 1][0] - c[i][0]) * u, y = c[i][1] + (c[i + 1][1] - c[i][1]) * u, r = c[i][2] + (c[i + 1][2] - c[i][2]) * u;
            sh_rod(mb, at3(o, x + r * 1.1f, y, -r * 0.36f), at3(o, x + r * 1.1f, y, r * 0.36f), 0.32f, 0.32f, 4, 0x8C7850, 1);
        }
    for (int s = -1; s <= 1; s += 2) { /* shoulders and hips */
        if (d) sh_ball(mb, at3(o, 3.8f, 13.0f, s * 5.0f), 2.9f, 2.7f, n - 2, GREEN);
        if (d) sh_ball(mb, at3(o, 0, -0.4f, s * 5.0f), 4.7f, 4.9f, n - 1, GREEN);
        if (d > 1) for (int k = 0; k < 4; k++) sh_turn(mb, at3(o, 3.0f + 1.6f * (k & 1), 15.0f - 0.5f * (k >> 1), s * (4.4f + 1.5f * (k >> 1))), 8, 0.55f, 0.55f, 0.75f, DARK, 1); /* studs */
        if (d > 1) for (int k = 0; k < 9; k++) /* scales on its sides */
            sh_ball(mb, at3(o, -1.5f + 1.9f * (k % 3) + 0.35f * (k / 3), 2.5f + 3.6f * (k / 3) + 0.8f * (k & 1), s * (6.3f - 0.75f * (k / 3) - 0.3f * (k % 3))), 0.95f, 0.75f, 5, k & 1 ? DARK : 0x4E7E4A);
    }
    static const f32 q[6][4] = {{-7.2f, 0.8f, 3.4f, 0.95f}, {-6.0f, 5.6f, 4.7f, 0.75f}, {-3.8f, 11.0f, 5.2f, 0.6f}, {-0.8f, 15.8f, 4.3f, 0.6f}, {2.4f, 19.4f, 3.2f, 0.65f}, {4.8f, 22.2f, 2.2f, 0.7f}};
    for (int i = 0; i < 6; i++) {
        if (!d && (i & 1)) continue;
        plate(mb, o, q[i][0], q[i][1], d ? (i & 1 ? 1.1f : -1.1f) : 0, q[i][2], q[i][3]);
        if (d > 1) plate(mb, o, q[i][0] + 0.9f, q[i][1] + 1.6f, i & 1 ? -2.2f : 2.2f, q[i][2] * 0.5f, q[i][3]);
    }
}
static void head(MeshBuilder *mb, Vec3 o, int d) {
    int n = SIDES(d);
    sh_rod(mb, at3(o, -1.6f, 1.0f, 0), at3(o, 4.4f, 2.6f, 0), 3.4f, 3.3f, n, GREEN, 1);
    sh_rod(mb, at3(o, 3.6f, 2.0f, 0), at3(o, 10.4f, 1.5f, 0), 3.0f, 2.1f, n, GREEN, 0);
    for (int s = -1; s <= 1; s += 2) {
        if (d) sh_rod(mb, at3(o, 0.6f, 3.4f, s * 2.0f), at3(o, -2.8f, 6.6f, s * 3.0f), 0.95f, 0.1f, 5, BONE, 0); /* horns */
        sh_ball(mb, at3(o, 5.0f, 3.9f, s * 2.0f), 1.05f, 1.05f, d ? 6 : 4, 0xD9A52B);
        if (d) sh_ball(mb, at3(o, 5.75f, 4.0f, s * 2.35f), 0.5f, 0.65f, 5, 0x1B1B1B);
        if (d) sh_rod(mb, at3(o, 3.4f, 5.2f, s * 2.6f), at3(o, 6.6f, 4.7f, s * 1.6f), 0.75f, 0.55f, 5, DARK, 1); /* its cross brows */
        if (d > 1) sh_ball(mb, at3(o, 10.4f, 2.8f, s * 0.9f), 0.5f, 0.45f, 5, 0x1B1B1B);
        if (d > 1) for (int k = 0; k < 5; k++) sh_rod(mb, at3(o, 5.2f + 1.2f * k, 0.1f, s * (2.4f - 0.16f * k)), at3(o, 5.3f + 1.2f * k, -1.35f + 0.25f * (k & 1), s * (2.3f - 0.16f * k)), 0.42f, 0.04f, 4, BONE, 0);
        if (d == 1) for (int k = 0; k < 2; k++) sh_rod(mb, at3(o, 7.0f + 2.4f * k, 0.1f, s * 1.9f), at3(o, 7.1f + 2.4f * k, -1.4f, s * 1.8f), 0.6f, 0.04f, 4, BONE, 0);
    }
    if (d > 1) for (int k = 0; k < 3; k++) sh_turn(mb, at3(o, 7.0f + 1.5f * k, 4.05f - 0.42f * k, 0), 8, 0.5f, 0.5f, 0.6f, DARK, 1); /* studs down its nose */
}
static void jaw(MeshBuilder *mb, Vec3 o, int d) {
    int n = SIDES(d);
    sh_rod(mb, at3(o, -1.0f, 0, 0), at3(o, 7.4f, -0.3f, 0), 2.3f, 1.6f, n, d ? SAND : GREEN, 1);
    if (d) sh_rod(mb, at3(o, 0.6f, 1.6f, 0), at3(o, 6.6f, 1.0f, 0), 1.2f, 0.8f, 5, 0xA8261C, 0); /* the tongue */
    if (d > 1) for (int s = -1; s <= 1; s += 2)
        for (int k = 0; k < 4; k++) sh_rod(mb, at3(o, 3.0f + 1.3f * k, 1.0f, s * (1.75f - 0.13f * k)), at3(o, 3.1f + 1.3f * k, 2.3f, s * (1.7f - 0.13f * k)), 0.36f, 0.04f, 4, BONE, 0);
}
static void arm(MeshBuilder *mb, Vec3 o, int d, f32 s) {
    int n = SIDES(d) - 1;
    sh_rod(mb, o, at3(o, 2.4f, -4.8f, s * 1.0f), 2.1f, 1.6f, n, GREEN, 0);
    sh_rod(mb, at3(o, 2.2f, -4.8f, s * 1.0f), at3(o, 7.4f, -5.6f, s * 0.2f), 1.65f, 1.3f, n, d > 1 ? 0x376339 : GREEN, 1);
    if (d) for (int k = -1; k <= 1; k++) {
        sh_rod(mb, at3(o, 7.2f, -5.5f, s * 0.2f + k * 0.85f), at3(o, 9.2f, -6.1f, s * 0.2f + k * 1.25f), 0.62f, 0.5f, 5, GREEN, 0);
        sh_rod(mb, at3(o, 9.0f, -6.0f, s * 0.2f + k * 1.22f), at3(o, 10.3f, -7.3f, s * 0.2f + k * 1.3f), 0.48f, 0.05f, 4, BONE, 0);
    }
    if (d > 1) for (int k = 0; k < 3; k++) sh_ball(mb, at3(o, 0.4f + k * 1.0f, -1.6f - k * 1.7f, s * (1.9f + 0.25f * k)), 0.65f, 0.6f, 5, DARK);
}
static void leg(MeshBuilder *mb, Vec3 o, int d) {
    int n = SIDES(d);
    sh_rod(mb, o, at3(o, 2.4f, -7.6f, 0), 4.5f, 3.5f, n, GREEN, 0);
    if (d) sh_ball(mb, at3(o, 2.5f, -7.7f, 0), 3.6f, 3.3f, n, GREEN);
    sh_rod(mb, at3(o, 2.3f, -7.6f, 0), at3(o, -0.6f, -14.8f, 0), 3.4f, 2.8f, n, d > 1 ? 0x376339 : GREEN, 0);
    sh_rod(mb, at3(o, -2.4f, -15.0f, 0), at3(o, 5.0f, -15.7f, 0), 2.6f, 2.0f, n, DARK, 1);
    if (d) for (int k = -1; k <= 1; k++) {
        sh_rod(mb, at3(o, 3.6f, -15.7f, k * 1.7f), at3(o, 7.0f, -16.1f, k * 2.3f), 1.35f, 1.0f, d > 1 ? 6 : 5, DARK, 1);
        sh_rod(mb, at3(o, 6.8f, -15.9f, k * 2.3f), at3(o, 9.0f, -16.8f, k * 2.6f), 0.8f, 0.06f, 5, BONE, 0);
    }
    if (d > 1) for (int s = -1; s <= 1; s += 2) for (int k = 0; k < 4; k++) sh_ball(mb, at3(o, 0.2f + 1.2f * (k & 1) + 0.4f * k, -2.2f - 1.9f * k, s * (4.0f - 0.25f * k)), 0.85f, 0.75f, 5, k & 1 ? DARK : 0x4E7E4A);
}
static const f32 k_tail[4] = {5.6f, 3.9f, 2.4f, 0.35f}, k_tail_l = 8.5f;
static void tail(MeshBuilder *mb, Vec3 o, int d, int k) {
    sh_rod(mb, at3(o, 0.8f, 0, 0), at3(o, -k_tail_l, -1.2f, 0), k_tail[k], k_tail[k + 1], SIDES(d), k & 1 && d > 1 ? 0x376339 : GREEN, 0);
    if (!d) return;
    for (int i = 0; i < 2; i++) {
        f32 u = 0.2f + 0.5f * i, r = k_tail[k] + (k_tail[k + 1] - k_tail[k]) * u;
        plate(mb, o, -k_tail_l * u, r * 0.85f - 1.2f * u, 0, 3.2f - 0.9f * k - 0.3f * i, 0.8f);
        if (d > 1) for (int s = -1; s <= 1; s += 2) sh_ball(mb, at3(o, -k_tail_l * u - 1.0f, 0.4f, s * r * 0.86f), 0.8f - 0.15f * k, 0.65f - 0.12f * k, 5, DARK);
    }
}

static const Vec3 J_HEAD = {7.8f, 22.0f, 0}, J_JAW = {2.4f, -0.6f, 0}, J_TAIL = {-4.6f, -1.6f, 0};
#define J_ARM(s) v3(4.4f, 13.0f, (s) * 5.6f)

static Model *build(Arena *a, int d, int k) {
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 64.0f)) return NULL;
    u32 tex = art_tex(ART_PLAIN);
    if (tex) mb_plain(tex), mb_plain_kind(PLAIN_STONE);
    Vec3 o = v3(0, 0, 0);
    switch (k) {
    case P_BODY: body(&mb, o, d); break;
    case P_HEAD: head(&mb, o, d); break;
    case P_JAW: jaw(&mb, o, d); break;
    case P_ARM_L: arm(&mb, o, d, -1.0f); break;
    case P_ARM_R: arm(&mb, o, d, 1.0f); break;
    case P_LEG: leg(&mb, o, d); break;
    case P_TAIL0: case P_TAIL1: case P_TAIL2: tail(&mb, o, d, k - P_TAIL0); break;
    default: /* all of it in one, standing still */
        o.y = HIP;
        body(&mb, o, 0);
        head(&mb, v3_add(o, J_HEAD), 0);
        jaw(&mb, v3_add(o, v3_add(J_HEAD, J_JAW)), 0);
        for (int s = -1; s <= 1; s += 2) arm(&mb, v3_add(o, J_ARM(s)), 0, (f32)s), leg(&mb, v3(0, HIP, s * 5.4f), 0);
        for (int i = 0; i < 3; i++) tail(&mb, v3_add(o, v3(J_TAIL.x - i * k_tail_l, J_TAIL.y - i * 1.2f, 0)), 0, i);
    }
    if (tex) mb_plain(0);
    return mb_finish(&mb, "brickosaurus");
}

void kaiju_init(Arena *a, const char *root) {
    memset(&K, 0, sizeof K);
    housefire_init(a);
    size_t was = a->used;
    for (int d = 1; d <= LEVELS; d++)
        for (int k = 0; k < NPARTS; k++) K.part[d - 1][k] = build(a, d, k);
#ifndef __3DS__ /* (there the moving parts are used far away too) */
    K.far = build(a, 0, NPARTS);
#endif
    K.roar[0] = snd_load(a, root, "sfx/kaiju_roar0.bra");
#ifndef __3DS__ /* (there the other one again, higher) */
    K.roar[1] = snd_load(a, root, "sfx/kaiju_roar1.bra");
#endif
    K.next = KAIJU_FIRST;
    g_nway = g_way_done = 0;
    K.ped = K.car = K.flying = K.lane = K.prev = K.foe = -1;
    kaijufoe_init();
    dung_init(a);
    int tris[LEVELS] = {0};
    for (int d = 0; d < LEVELS; d++) for (int k = 0; k < NPARTS; k++) if (K.part[d][k]) tris[d] += (int)K.part[d][k]->h->nidx / 3 * (k == P_LEG ? 2 : 1);
    LOG("kaiju: %d KB, triangles far %d, near %d, close %d", (int)((a->used - was) >> 10), K.far ? (int)K.far->h->nidx / 3 : 0, tris[0], tris[LEVELS - 1]);
}

/* ---- where it is ---- */
static f32 dist_near(const Play *p, f32 r) { return CLAMP(1.0f - v3_dist_xz(K.pos, p->me) / r, 0.0f, 1.0f); }
static Vec3 ahead(f32 yaw) { return v3(cosf(yaw), 0, -sinf(yaw)); }
static f32 wrap(f32 a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}
static int awake(void) { return K.st == K_WADE || K.st == K_WALK; }
int kaiju_where(Vec3 *at) {
    *at = K.pos;
    return awake();
}
int kaiju_inside(Vec3 q, f32 pad) {
    if (K.st == K_OFF || K.st == K_DYING) return 0;
    f32 y = q.y - K.pos.y;
    if (y < -pad || y > TALL + pad) return 0;
    Vec3 f = ahead(K.yaw), d = v3_sub(q, K.pos);
    f32 x = d.x * f.x + d.z * f.z, z = d.x * -f.z + d.z * f.x;
    if (y > 32.0f * SC) x -= 10.0f * SC; /* the head is in front */
    return x * x * 0.8f + z * z < (8.5f * SC + pad) * (8.5f * SC + pad);
}
static void hurt(int dmg) {
    if (dmg <= 0 || K.st == K_OFF || K.st == K_DYING) return;
    K.hp -= dmg, K.hurt_t = FLASH_T;
}
void kaiju_blast(Vec3 c, f32 r, f32 size) {
    if (!kaiju_inside(c, MIN(r * 0.4f, 8.0f))) return;
    int d = size > 3.0f ? ROCKET : size > 1.2f ? 25 : 12;
    K.hate += (f32)d; /* rockets; the tank, the dragon; the spaceship's little ones (it fires faster) */
    hurt(d), K.blast_n++, K.by_him = 1; /* (play_blast: always his own) */
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: blown at for %d, %d left", d, K.hp);
}

void kaiju_shelled(Vec3 at) {
    if (!kaiju_inside(at, 3.0f)) return;
    hurt(KFOE_SHELL), K.hate_n += KFOE_SHELL;
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: a shell hit it, %d left", K.hp);
}

int kaiju_near(Vec3 from, f32 r, Vec3 *at) {
    *at = K.pos;
    return K.st != K_OFF && K.st != K_DYING && v3_dist_xz(from, K.pos) < r + 9.0f * SC;
}

/* the place out in the sea: off the beach, deep enough, as far from any land as it gets within sight of it */
static Vec3 find_home(const World *w) {
    const Vec3 beach = v3(-1174.0f, 0, -280.0f);
    const HeightField *f = &w->hf[0];
    Vec3 best = v3(0, -1e9f, 0);
    f32 bs = -1e9f;
    for (int i = 0; i < 48; i++)
        for (f32 r = 90.0f; r <= 190.0f; r += 20.0f) {
            f32 a = 6.2831853f * i / 48.0f, h, land = 200.0f;
            Vec3 q = v3(beach.x + cosf(a) * r, w->sea_level - SUNK, beach.z + sinf(a) * r);
            if (q.x < f->x0 + 45 || q.z < f->z0 + 45 || q.x > f->x0 + (f->nx - 1) * f->cell - 45 || q.z > f->z0 + (f->nz - 1) * f->cell - 45) continue;
            for (int k = 0; k < 16; k++)
                for (f32 e = 0; e < land; e += 12.0f)
                    if (!world_terrain(w, q.x + cosf(k * 0.3927f) * e, q.z + sinf(k * 0.3927f) * e, &h, NULL) || h > w->sea_level - 1.0f) {
                        if (h > w->sea_level - 1.0f) land = MIN(land, e);
                        break;
                    }
            f32 s = MIN(land, 110.0f) - fabsf(r - 150.0f) * 0.4f;
            if (land > 35.0f && s > bs) bs = s, best = q;
        }
    return best;
}
static void to_sea(Play *p) {
    K.st = K_SEA, K.act = A_NONE, K.t = 0, K.go = 0, K.hunt = K.bored = K.calm = 0, K.been = K.ramp = K.focus = K.goal_on = 0, K.hate = K.hate_n = K.focus_no = 0, K.sink = 0, K.lane = K.prev = -1, K.wait = TESTENV("BRW_KAIJU_WAKE") ? (f32)atof(TESTENV("BRW_KAIJU_WAKE")) : 1e9f, K.at_air = 0, K.by_him = 0;
    K.pos = K.home;
    Vec3 d = v3_sub(v3(-1174.0f, 0, -280.0f), K.home);
    K.yaw = atan2f(-d.z, d.x) + 0.5f;
    K.last_shot = p->cmb->nshot;
}

/* ---- the roads: from sample to sample like a car, a new way at a junction - mostly towards the town ---- */
static int road_of(const World *w, int g) {
    for (int r = 0; r < w->nlroad; r++) if (g >= w->lroad[r].first && g < w->lroad[r].first + w->lroad[r].n) return r;
    return -1;
}
static int lane_ok(const World *w, int g) { /* (it does not fit in a tunnel) */
    f32 h;
    int r = road_of(w, g);
    return r >= 0 && r != w->ip_lroad && (!world_terrain(w, w->lane[g].x, w->lane[g].z, &h, NULL) || h < w->lane[g].y + 5.0f);
}
static int nearest(const World *w, Vec3 q) {
    int b = -1;
    f32 bd = 1e12f;
    for (int g = 0; g < w->nlane; g++) {
        f32 d = v3_dist2_xz(w->lane[g], q);
        if (d < bd && lane_ok(w, g)) bd = d, b = g;
    }
    return b;
}
static int ways(const World *w, int g, int from, int *out, int *on) { /* the samples g leads to (up to 8), without from; on: straight ahead (-1: none) */
    int n = 0, r = road_of(w, g);
    *on = -1;
    if (r < 0) return 0;
    const __typeof__(w->lroad[0]) *rd = &w->lroad[r];
    int i = g - rd->first;
#define WAY(x) do { int x_ = (x); if (x_ >= 0 && x_ < w->nlane && x_ != from && n < 8 && (g_nway ? g_way[x_] != WAY_NONE : lane_ok(w, x_))) out[n++] = x_; } while (0)
    if (i > 0 || rd->loop) WAY(rd->first + (i + rd->n - 1) % rd->n);
    if (i < rd->n - 1 || rd->loop) WAY(rd->first + (i + 1) % rd->n);
    if (n == 1) *on = out[0];
    for (int e = 0; e < 2; e++) if (i == (e ? rd->n - 1 : 0) && rd->end_road[e] >= 0) WAY(w->lroad[rd->end_road[e]].first + rd->end_s[e]);
    for (int j = 0; j < w->ntj; j++) {
        const __typeof__(w->tj[0]) *t = &w->tj[j];
        const int side = w->lroad[t->side].first + (t->end ? w->lroad[t->side].n - 1 : 0), main_ = w->lroad[t->main].first + t->s;
        if (g == main_) WAY(side);
        if (g == side) WAY(main_);
    }
#undef WAY
    return n;
}
/* how far (samples by road) every piece of road is from the middle of the town: 0 in it. Once, before it comes ashore */
static Vec3 g_mid;
static void town_ways(const World *w) {
    Vec3 c = v3(0, 0, 0);
    int k = 0, more = 1, sweeps = 0, in = 0;
    if (w->bank_on) c = v3_add(c, w->bank_c[0]), k++;
    if (w->dj_on) c = v3_add(c, w->dj_front), k++;
    if (w->burger_on) c = v3_add(c, w->burger_p), k++;
    g_nway = 0;
    if (!k || w->nlane > MAX_WAY) { LOG("kaiju: no way to the town (%d road samples)", w->nlane); return; }
    g_mid = c = v3_scale(c, 1.0f / (f32)k);
    for (int g = 0; g < w->nlane; g++) g_way[g] = !lane_ok(w, g) ? WAY_NONE : v3_dist_xz(w->lane[g], c) < MID_R ? 0 : WAY_FAR, in += g_way[g] == 0;
    for (; more && sweeps < 40; sweeps++) { /* (to and fro along the roads: few sweeps) */
        more = 0;
        for (int q = 0; q < w->nlane; q++) {
            int g = sweeps & 1 ? w->nlane - 1 - q : q, out[8], on;
            if (g_way[g] == WAY_NONE || !g_way[g]) continue;
            for (int m = ways(w, g, -1, out, &on) - 1; m >= 0; m--)
                if (g_way[out[m]] < WAY_FAR && g_way[out[m]] + 1 < g_way[g]) g_way[g] = (u16)(g_way[out[m]] + 1), more = 1;
        }
    }
    g_nway = w->nlane;
    LOG("kaiju: the town's middle %.0f %.0f, %d of %d road samples in it, %d sweeps", c.x, c.z, in, w->nlane, sweeps);
}
static int next_sample(const World *w, int g, int from) {
    int out[8], on, n = ways(w, g, from, out, &on);
    if (!n) return from; /* a dead end: back */
    if (n > 1 && K.goal_on) { /* after somebody: the way that comes nearest */
        int best = 0;
        for (int i = 1; i < n; i++) if (v3_dist2_xz(w->lane[out[i]], K.goal) < v3_dist2_xz(w->lane[out[best]], K.goal)) best = i;
        return out[best];
    }
    if (n > 1 && g_nway && (!K.been || (v3_dist_xz(K.pos, g_mid) > TOWN_R && play_rnd(0, 1) < TOWN_PULL))) { /* a junction: mostly towards the town, and round in it */
        int best = WAY_NONE, m = 0, keep = 0;
        for (int i = 0; i < n; i++) best = MIN(best, g_way[out[i]]);
        for (int i = 0; i < n; i++) if (g_way[out[i]] == best) keep |= out[i] == on, out[m++] = out[i];
        n = m;
        if (!keep) on = -1;
    }
    if (on >= 0 && play_rnd(0, 1) < 0.55f) return on;
    return out[(int)play_rnd(0, n - 0.01f)];
}

/* ---- what it does to things ---- */
static int can_take(const Peds *ps, int i) {
    const Ped *o = &ps->p[i];
    return o->active && o->hp > 0 && (o->state == PED_WALK || o->state == PED_LIE) && !o->held && !o->riding && !o->seated && !o->guide && !o->nursery && !o->nohurt && !o->skuddi &&
           !o->shadow && !o->army && !o->goblin && !o->pal && !o->gunn && !o->medic && !o->dhelp && !o->noob && o->frozen_t <= 0 && (o->giant_t > 0 || !peds_loyal(ps, i)); /* (Redbeard's own only when they shot at it) */
}
static int is_foe(const TrafficCar *c) { return c->active && c->hp > 0 && !c->held && (c->tank == KFOE_TANK || c->resc == KFOE_POLICE); }
static int car_free(const TrafficCar *c) { return is_foe(c) || (c->active && c->hp > 0 && !c->held && !c->tank && !c->gov && !c->amb && !c->resc && c->taxi == 0 && !c->goal_on && !c->driver && c->boff.y < 1.0f); }

static void hit_hero(Play *p, f32 dmg, f32 up) {
    Combat *c = p->cmb;
    if (c->dead_t > 0 || p->peds->hero_safe || peds_hero_inside() || giga_active()) return;
    if (p->pl->in_car) c->car_hp -= dmg * 0.4f, c->car_hurt_t = 0.4f;
    else {
        combat_damage(c, dmg);
        if (up > 0 && !p->pl->swimming) {
            Vec3 d = v3_norm(v3(p->me.x - K.pos.x, 0, p->me.z - K.pos.z));
            p->pl->hero.vel = v3(d.x * 16.0f, up, d.z * 16.0f), p->pl->hero.on_ground = 0, p->pl->fling_t = 1.6f;
        }
    }
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: hits Redbeard for %.1f, health %.1f", dmg, c->hp);
}
/* everything within r of c: people die or fly, cars go up or are flung, the street's things break; Redbeard is not in this */
static int smash(Play *p, Vec3 c, f32 r, int kill, f32 up) {
    Peds *ps = p->peds;
    World *w = p->w;
    int n = 0;
    peds_npc_src = 1, peds_area_src = 1;
    for (int i = 0; i < MAX_PEDS; i++) {
        if (i == K.ped || !can_take(ps, i)) continue;
        Vec3 d = v3_sub(ps->p[i].a.pos, c);
        f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (l > r || fabsf(d.y) > 14.0f) continue;
        peds_hurt(ps, i, kill || l < r * 0.5f ? 99 : 1, v3(d.x / l, 0.5f, d.z / l), up), n++;
    }
    peds_npc_src = 0, peds_area_src = 0;
    for (int k = 0; k < p->traffic->n; k++) {
        TrafficCar *t = &p->traffic->cars[k];
        if (!t->active || t->held || t->hp <= 0 || k == K.flying) continue;
        Vec3 d = v3_sub(v3_add(t->pos, t->boff), c);
        f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (l > r + 2.0f || fabsf(d.y) > 14.0f) continue;
        if (t->tank) { t->hp -= kill ? 22 : 12, t->hit_t = 0.3f, n++; continue; }
        if (kill || l < r * 0.4f) traffic_wreck(t), n++;
        else if (t->boff.y < 0.5f) t->bvel = v3(d.x / l * up, 16.0f, d.z / l * up), t->bspin = k & 1 ? 7.0f : -7.0f, t->speed = 0, t->stun = 2.0f, n++;
    }
    police_blast(c, r * 0.7f);
    for (int b = 0; b < w->nbrk; b++) {
        Vec3 d = v3_sub(w->brk[b].p, c);
        if (d.x * d.x + d.z * d.z < r * r && fabsf(d.y) < 16.0f && smash_prop(w, b, v3_norm(v3(d.x, 0.6f, d.z)), 30.0f)) n++;
    }
    return n;
}
static void thud(Play *p, Vec3 at, f32 k) { /* a heavy step: DONG */
    f32 near = CLAMP(1.0f - v3_dist_xz(at, p->me) / 260.0f, 0.0f, 1.0f);
    if (near <= 0) return;
    if (p->sfx->boom) snd_play(p->sfx->boom, k * near, 0.34f, play_pan_of(p, at), 0);
    combat_kick(p->cmb, k * near * near * 1.1f, 0.8f * k * near, 0.25f);
}
static void roar(Play *p, int k, f32 pitch) {
    f32 near = MAX(0.12f, dist_near(p, 480.0f));
    const Sound *s = K.roar[k] ? K.roar[k] : K.roar[0];
    if (s) snd_play(s, 1.3f * near, K.roar[k] ? pitch : pitch * 1.3f, play_pan_of(p, K.pos), 0);
}
static Vec3 hand(void) { return K.posed ? m4_point(&K.m[P_ARM_R], v3(9.0f, -7.5f, 0)) : v3_add(K.pos, v3(0, 24.0f * SC, 0)); }
static Vec3 mouth(void) { return K.posed ? m4_point(&K.m[P_HEAD], v3(10.0f, -0.6f, 0)) : v3_add(K.pos, v3(0, 38.0f * SC, 0)); }

static Vec3 rear(void) { return m4_point(&K.m[P_BODY], v3(-8.6f, -4.6f, 0)); }

static void drop(Play *p) { /* whatever it holds */
    dung_out(K.pos, 0);
    if (K.ped >= 0 && p->peds->p[K.ped].active && p->peds->p[K.ped].held) peds_throw(p->peds, K.ped, v3(0, 0, 0));
    if (K.car >= 0 && p->traffic->cars[K.car].held) traffic_let_go(p->traffic, p->w, K.car);
    K.ped = K.car = -1;
}
static void act(Play *p, int k) {
    K.act = k, K.t = 0, K.did = 0, K.at_air = K.at_house = 0;
    if (k == A_ROAR) roar(p, 0, 1.0f);
    if (k == A_FIRE) roar(p, 1, 0.9f);
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: act %d at %.0f %.0f, %.0f from him (f%d)", k, K.pos.x, K.pos.z, v3_dist_xz(K.pos, p->me), p->frame);
}
static int flying(const Play *p) { return p->pl->in_car && p->pl->heli && !p->pl->car.on_ground; }
/* those who attack it come first: the vehicle, then whoever shot at it. 1: it does something about them; at: where they are */
static int foes(const Play *p, Vec3 *at, int *car, int *ped) {
    *car = kaijufoe_car(p->traffic), *ped = -1;
    if (*car >= 0 && v3_dist_xz(p->traffic->cars[*car].pos, K.pos) < 150.0f) { *at = p->traffic->cars[*car].pos; return 1; }
    *car = -1;
    if (K.foe >= 0 && K.foe_t > 0 && can_take(p->peds, K.foe) && v3_dist_xz(p->peds->p[K.foe].a.pos, K.pos) < 120.0f) { *ped = K.foe, *at = p->peds->p[K.foe].a.pos; return 1; }
    return 0;
}
static int strike_back(Play *p) {
    Vec3 at, f = ahead(K.yaw);
    int car, ped;
    if (!foes(p, &at, &car, &ped) || fabsf(at.y - K.pos.y) > 25.0f) return 0;
    Vec3 d = v3_sub(at, K.pos);
    f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, c = (d.x * f.x + d.z * f.z) / l, r = play_rnd(0, 1);
    int k = 0;
    if (l < 46.0f && l > 15.0f && c > 0.4f && r < 0.6f) k = car >= 0 ? A_CAR : r < 0.3f ? A_SPIT : A_PED;
    else if (l < 82.0f && l > 24.0f && c > 0.5f) k = A_FIRE;
    else if (l < STAMP_R) k = c < -0.2f ? A_TAIL : A_STAMP;
    if (!k) return 0;
    K.aim = at, K.car = k == A_CAR ? car : -1, K.ped = k == A_PED || k == A_SPIT ? ped : -1, K.at_foe = 1;
    act(p, k);
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: strikes back at %s %d", car >= 0 ? "vehicle" : "figure", car >= 0 ? car : ped);
    return 1;
}
void kaiju_punch(Play *p, int dmg) {
    hurt(dmg), K.hate += (f32)dmg, K.by_him = 1;
    if (K.act != A_NONE && K.st == K_WALK) drop(p), K.act = A_NONE;
    K.cool = 1.2f;
    roar(p, K.hp & 1, 1.1f);
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: struck by the giant for %d, %d left", dmg, K.hp);
}
/* sets fire to the people and cars within r of c (and hr over or under it); Redbeard is not in this */
static int scorch(Play *p, Vec3 c, f32 r, f32 hr, int all) { /* all: whoever and whatever it is (the lava), not only what it goes for itself */
    Peds *ps = p->peds;
    Traffic *tr = p->traffic;
    int n = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *o = &ps->p[i];
        if (all ? !o->active || o->hp <= 0 || o->state != PED_WALK || o->held || o->riding || o->nursery || o->slimed_t > 0 : !can_take(ps, i)) continue;
        Vec3 q = v3_sub(o->a.pos, c);
        if (q.x * q.x + q.z * q.z < r * r && fabsf(q.y) < hr) peds_npc_src = 1, peds_ignite(ps, i), peds_npc_src = 0, n++;
    }
    for (int i = 0; i < tr->n; i++) if ((car_free(&tr->cars[i]) || (all && tr->cars[i].active && tr->cars[i].hp > 0 && !tr->cars[i].held && tr->cars[i].boff.y < 1.0f)) && tr->cars[i].burn_t <= 0 && v3_dist_xz(tr->cars[i].pos, c) < r + 0.5f && fabsf(tr->cars[i].pos.y - c.y) < hr + 6.0f) {
        if (tr->cars[i].tank) tr->cars[i].hp -= 3, tr->cars[i].hit_t = 0.2f;
        else tr->cars[i].burn_t = 1.6f;
        n++;
    }
    return n;
}
static void dung(Play *p, f32 dt) { /* what it left on the ground: hot */
    Vec3 c;
    f32 r;
    if (dung_update(p, dt, &c)) {
        thud(p, c, 1.2f);
        smash(p, c, 20.0f, 1, 30.0f);
        f32 v = CLAMP(1.0f - v3_dist_xz(c, p->me) / 260.0f, 0.0f, 1.0f);
        if (dragon_fart()) snd_play(dragon_fart(), v, 0.8f, play_pan_of(p, c), 0);
        if (p->sfx->burn) snd_play(p->sfx->burn, v, 0.55f, play_pan_of(p, c), 0);
    }
    if (!dung_lava(&c, &r) || (K.scald -= dt) > 0) return;
    K.scald = 0.25f;
    int n = scorch(p, c, r, 7.0f, 1);
    n += police_scorch(c, r);
    PlayerState *g = p->pl;
    for (int i = 0; i < g->nparked && !g->burn_parked && g->burn_t <= 0; i++) { /* parked ones, one after the other (his own on the car park are kept) */
        Parked *k = &g->parked[i];
        if (k->burning || k->heli >= 2 || v3_dist_xz(k->pos, c) > r || fabsf(k->pos.y - c.y) > 7.0f || play_in_car_park(p->w, k->pos)) continue;
        k->burning = g->burn_parked = g->burn_npc = 1, g->burn_t = 1.6f, n++;
        if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: the lava sets parked vehicle %d on fire", i);
    }
    if (v3_dist_xz(p->me, c) < r * 0.95f && fabsf(p->me.y - c.y) < 7.0f && (p->pl->in_car ? !p->pl->heli || p->pl->car.on_ground : p->pl->hero.on_ground)) hit_hero(p, 1.5f, 0), n++;
    if (n && TESTENV("BRW_LOGKAIJU")) LOG("kaiju: the lava burns %d", n);
}
/* what it would like to do now */
static void think(Play *p) {
    K.at_foe = 0;
    if (K.relief == 0) K.relief = K.clock + play_rnd(18.0f, 35.0f);
    if (!TESTENV("BRW_KAIJU_ACT") && !K.focus && K.clock > K.relief && !dung_busy() && K.pos.y > p->w->sea_level + 1.0f) { act(p, A_SQUAT); return; }
    Vec3 f = ahead(K.yaw), roof;
    if (!TESTENV("BRW_KAIJU_ACT") && K.focus != 1 && (K.focus == 2 || play_rnd(0, 1) < 0.12f) && strike_back(p)) return;
    if (K.focus == 2) return;
    int ped = -1, car = -1, crowd = 0, only = TESTENV("BRW_KAIJU_ACT") ? atoi(TESTENV("BRW_KAIJU_ACT")) : 0;
    f32 bp = 46.0f, bc = 48.0f, far = 1e9f;
    K.aim = v3_add(K.pos, v3_scale(f, 45.0f));
    for (int i = 0; i < MAX_PEDS; i++) {
        if (!can_take(p->peds, i)) continue;
        Vec3 d = v3_sub(p->peds->p[i].a.pos, K.pos);
        f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, c = (d.x * f.x + d.z * f.z) / l;
        if (fabsf(d.y) > 12.0f) continue;
        crowd += l < STAMP_R;
        if (l > 14.0f && l < bp && c > 0.45f) bp = l, ped = i;
        if (l > 24.0f && l < 66.0f && c > 0.5f && l < far) far = l, K.aim = p->peds->p[i].a.pos;
    }
    for (int i = 0; i < p->traffic->n; i++) {
        const TrafficCar *t = &p->traffic->cars[i];
        if (!car_free(t)) continue;
        Vec3 d = v3_sub(t->pos, K.pos);
        f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, c = (d.x * f.x + d.z * f.z) / l;
        if (fabsf(d.y) > 12.0f) continue;
        if (l > 15.0f && l < bc && c > 0.35f) bc = l, car = i;
        if (l > 26.0f && l < 70.0f && c > 0.5f && l < far) far = l, K.aim = t->pos;
    }
    Vec3 h = v3_sub(p->me, K.pos);
    f32 hd = sqrtf(h.x * h.x + h.z * h.z) + 1e-3f, hc = (h.x * f.x + h.z * f.z) / hd, r = play_rnd(0, 1);
    int him = K.hunt > 0 && !flying(p) && p->cmb->dead_t <= 0 && fabsf(h.y) < 30.0f;
    if (only > 0 && only < NACTS) {
        if ((only == A_PED || only == A_SPIT) && ped < 0) return;
        if (only == A_CAR && car < 0) return;
        if (only == A_SQUAT && dung_busy()) return;
        K.ped = only == A_PED || only == A_SPIT ? ped : -1, K.car = only == A_CAR ? car : -1;
        act(p, only);
        return;
    }
    if (K.focus == 1 && !flying(p)) { /* only him */
        if (hd < 36.0f) act(p, hc < -0.1f ? A_TAIL : r < 0.6f ? A_STAMP : A_TAIL);
        else if (hd < 85.0f && hc > 0.45f && fabsf(h.y) < 45.0f) K.aim = p->me, act(p, A_FIRE);
        return;
    }
    /* everything it can do now, and of that rather what it has not just done */
    f32 q[NACTS + 1] = {0}, sum = 0;
    if (ped >= 0) q[A_PED] = 5.0f, q[A_SPIT] = 5.0f;
    if (car >= 0) q[A_CAR] = 5.0f;
    if (far < 1e8f) q[A_FIRE] = 1.5f;
    if (crowd) q[A_STAMP] = 1.5f + crowd * 0.5f, q[A_TAIL] = 1.5f + crowd * 0.5f;
    if (him && hd < 70.0f && hd > 22.0f && hc > 0.45f) q[A_FIRE] += 3.0f, K.aim = r < 0.6f || far > 1e8f ? p->me : K.aim;
    if (him && hd < 36.0f) q[hc < -0.1f ? A_TAIL : A_STAMP] += 5.0f;
    q[A_ROAR] = 0.5f;
    if (housefire_find(p->w, K.pos, f, &roof)) q[NACTS] = 1.2f; /* (a house) */
    for (int k = 0; k <= NACTS; k++) sum += q[k] *= k == K.last[0] ? 0.1f : k == K.last[1] ? 0.5f : 1.0f;
    f32 at = play_rnd(0, sum);
    int k = 0;
    while (k < NACTS && (at -= q[k]) >= 0) k++;
    if (q[k] <= 0 || (sum < 1.8f && play_rnd(0, 1) < (sum < 0.6f ? 0.96f : 0.8f))) return; /* (nobody about: on along the road) */
    K.last[1] = K.last[0], K.last[0] = k;
    if (k == NACTS) { K.aim = roof; act(p, A_FIRE); K.at_house = 1; return; }
    K.ped = k == A_PED || k == A_SPIT ? ped : -1, K.car = k == A_CAR ? car : -1;
    act(p, k);
}
static f32 ease(f32 t) { t = CLAMP(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

static int free_way(const World *w, Vec3 to);
/* the nearest car or figure it could take: it goes there. 0: none about */
static int find_prey(Play *p) {
    f32 best = 120.0f;
    int one = 0;
    for (int i = 0; i < p->traffic->n; i++) {
        const TrafficCar *t = &p->traffic->cars[i];
        f32 d = v3_dist_xz(t->pos, K.pos) * (K.last[0] == A_CAR ? 1.6f : 0.6f);
        if (car_free(t) && fabsf(t->pos.y - K.pos.y) < 12.0f && d < best && free_way(p->w, t->pos)) best = d, K.prey = t->pos, one = 1;
    }
    for (int i = 0; i < MAX_PEDS; i++) {
        f32 d = v3_dist_xz(p->peds->p[i].a.pos, K.pos);
        if (d < best && can_take(p->peds, i) && fabsf(p->peds->p[i].a.pos.y - K.pos.y) < 12.0f && free_way(p->w, p->peds->p[i].a.pos)) best = d, K.prey = p->peds->p[i].a.pos, one = 1;
    }
    return one;
}
static void long_walk(void) { K.calm = play_rnd(15.0f, 23.0f), K.ramp = 0, K.hunt = 0, K.lane = -1, K.goal_on = 0; }
/* whoever hurts it badly: it drops everything and goes for them */
static void focus_update(Play *p, f32 dt) {
    Vec3 at = p->me;
    int car, ped, he = p->cmb->dead_t <= 0 && !peds_hero_inside() && !p->peds->hero_safe, was = K.focus;
    K.hate = MAX(0.0f, K.hate - 1.5f * dt), K.hate_n = MAX(0.0f, K.hate_n - 1.0f * dt), K.focus_t -= dt, K.focus_no -= dt;
    if (K.st != K_WALK || TESTENV("BRW_KAIJU_ACT")) { K.focus = 0; return; }
    if (he && K.hate >= 9.0f) K.focus = 1, K.focus_t = 16.0f;
    else if (K.focus != 1 && K.hate_n >= 9.0f && K.focus_no <= 0 && foes(p, &at, &car, &ped)) K.focus = 2, K.focus_t = 10.0f;
    if ((K.focus == 1 && !he) || (K.focus == 2 && !foes(p, &at, &car, &ped))) K.focus_t = 0;
    if (K.focus && K.focus_t <= 0) {
        if (K.focus == 2) K.focus_no = 12.0f; /* (else a street full of guns would hold it for ever) */
        K.focus = 0, K.hate_n = 0, long_walk();
        return;
    }
    if (!K.focus) return;
    K.goal = K.focus == 1 ? p->me : at, K.goal_on = 1, K.calm = 0;
    if (K.focus == 1) K.hunt = MAX(K.hunt, 1.0f);
    if (was == K.focus) return;
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: goes for %s now (act %d dropped)", K.focus == 1 ? "Redbeard" : car >= 0 ? "a vehicle" : "a figure", K.act);
    drop(p), K.act = A_NONE, K.cool = 0.3f, K.lane = -1, K.foe_no = 0;
}

static void act_update(Play *p, f32 dt) {
    f32 was = K.t;
    K.t += dt;
#define AT(x) (was < (x) && K.t >= (x))
    Vec3 f = ahead(K.yaw);
    Peds *ps = p->peds;
    Traffic *tr = p->traffic;
    if (K.act == A_FIRE) {
        if (K.t > 1.0f && K.t < 3.5f) {
            Vec3 m = mouth(), d = v3_sub(K.aim, m);
            Vec3 fa;
            int fc, fp;
            if (K.at_house) { if (AT(1.6f)) K.did += housefire_light(p->w, K.aim); }
            else if (K.at_foe) { if (foes(p, &fa, &fc, &fp)) K.aim = v3_lerp(K.aim, fa, CLAMP(1.2f * dt, 0, 1)); }
            else if (K.at_air) { /* (slow and a poor shot: flying on, he is never hit) */
                Vec3 to = v3_sub(p->me, K.aim);
                f32 l = v3_len(to);
                if (l > 0.1f) K.aim = v3_add(K.aim, v3_scale(to, MIN(1.0f, AIR_AIM * dt / l)));
            } else if (K.hunt > 0) K.aim = v3_lerp(K.aim, p->me, CLAMP(1.1f * dt, 0, 1)); /* (it follows him, slower than he runs) */
            if (AT(1.05f) && p->sfx->burn) snd_play(p->sfx->burn, 1.2f * dist_near(p, 200.0f), 0.6f, play_pan_of(p, K.pos), 0);
            if ((K.sweep -= dt) <= 0) {
                K.sweep = 0.25f;
                K.did += scorch(p, K.aim, 7.5f, 9.0f, 0);
                Vec3 top;
                if (K.t > 2.0f && housefire_roof(p->w, K.aim.x, K.aim.z, &top) && top.y < mouth().y + 12.0f) housefire_light(p->w, top); /* (whatever it is after: the house there) */
                for (int b = 0; b < p->w->nbrk; b++) if (v3_len(v3_sub(p->w->brk[b].p, K.aim)) < 6.0f) K.did += smash_prop(p->w, b, v3_norm(v3(d.x, 8.0f, d.z)), 18.0f);
                if (v3_dist_xz(p->me, K.aim) < 6.5f && fabsf(p->me.y - K.aim.y) < 10.0f) hit_hero(p, 2.5f, 0);
            }
        }
    } else if (K.act == A_SQUAT) {
        const Sound *s = dragon_fart();
        f32 v = 2.4f * MAX(0.25f, dist_near(p, 420.0f)), out = (K.t - 1.8f) / 0.8f;
        if (AT(0.9f) && s) snd_play(s, v * 0.5f, 1.3f, play_pan_of(p, K.pos), 0); /* (a little one first) */
        if (AT(1.75f) && s) snd_play(s, v, 0.72f, play_pan_of(p, K.pos), 0), snd_play(s, v * 0.7f, 0.5f, play_pan_of(p, K.pos), 0); /* (the deep one alone is lost on small speakers) */
        if (out > 0 && !K.did) {
            dung_out(rear(), MIN(1.0f, out));
            if (out >= 1.0f) dung_drop(), K.did = 1, K.relief = K.clock + play_rnd(50.0f, 90.0f);
        }
    } else if (K.act == A_STAMP) {
        if (AT(1.15f)) {
            thud(p, K.pos, 1.5f);
            K.did = smash(p, K.pos, STAMP_R, 0, 30.0f), K.wave = 0.001f;
            if (v3_dist_xz(p->me, K.pos) < STAMP_R && (p->pl->in_car || p->pl->hero.on_ground) && fabsf(p->me.y - K.pos.y) < 10.0f) hit_hero(p, 7.0f, 17.0f); /* (jump, and it misses) */
        }
    } else if (K.act == A_TAIL) {
        f32 a = K.yaw + 3.14159265f + 6.2831853f * ease((K.t - 0.4f) / 1.5f);
        if (K.t > 0.45f && K.t < 1.85f && (K.sweep -= dt) <= 0) {
            K.sweep = 0.1f;
            for (f32 r = 18.0f; r < TAIL_R; r += 9.0f) {
                Vec3 q = v3_add(K.pos, v3_scale(ahead(a), r));
                K.did += smash(p, q, 7.5f, 0, 45.0f);
                if (v3_dist_xz(p->me, q) < 6.0f && fabsf(p->me.y - K.pos.y) < 5.0f && p->pl->fling_t <= 0) hit_hero(p, 5.0f, 20.0f);
            }
        }
        if (AT(0.5f) && p->sfx->swish) snd_play(p->sfx->swish, 1.5f * dist_near(p, 160.0f), 0.4f, play_pan_of(p, K.pos), 0);
    } else if (K.act == A_PED || K.act == A_SPIT) {
        Ped *o = K.ped >= 0 ? &ps->p[K.ped] : NULL;
        int spit = K.act == A_SPIT, held = o && o->active && o->held;
        if (AT(0.8f)) {
            if (o && can_take(ps, K.ped) && v3_dist_xz(o->a.pos, K.pos) < 50.0f) held = peds_snatch(ps, K.ped);
            else K.ped = -1;
        }
        if (K.t >= 0.8f && !held) { if (!spit || K.t < 3.6f) { K.ped = -1; if (K.t < k_act_t[K.act] - 0.5f && !K.did) K.t = k_act_t[K.act] - 0.5f; } }
        else if (held) {
            Vec3 to = spit && K.t > 1.9f ? v3_add(mouth(), v3_scale(f, -3.0f)) : hand();
            peds_hold(ps, K.ped, v3_lerp(o->a.pos, v3_add(to, v3(0, -1.5f, 0)), CLAMP(12.0f * dt, 0, 1)), K.yaw);
            f32 off = spit ? 3.6f : 2.05f;
            if (K.t >= off) {
                f32 a = K.yaw + play_rnd(-0.5f, 0.5f);
                peds_throw(ps, K.ped, v3(cosf(a) * 32.0f, spit ? 9.0f : 16.0f, -sinf(a) * 32.0f));
                if (spit && p->sfx->nslm) snd_play(p->sfx->slm[0], dist_near(p, 160.0f), 0.6f, play_pan_of(p, K.pos), 0);
                K.did = 1, K.ped = -1;
            }
        }
    } else if (K.act == A_CAR) {
        TrafficCar *c = K.car >= 0 ? &tr->cars[K.car] : NULL;
        if (AT(0.8f)) {
            if (c && car_free(c) && v3_dist_xz(c->pos, K.pos) < 54.0f) {
                if (is_foe(c)) kaijufoe_lost(c); /* (up it goes - even the tank) */
                c->held = 1, c->boff = v3(0, 0, 0);
            }
            else K.car = -1;
        }
        if (K.t >= 0.8f && K.car < 0 && !K.did && K.t < 2.3f) K.t = 2.3f;
        if (K.car >= 0 && c->held) {
            c->pos = v3_lerp(c->pos, v3_add(hand(), v3(0, -3.0f, 0)), CLAMP(10.0f * dt, 0, 1));
            if (K.t >= 2.1f) {
                f32 a = K.yaw + play_rnd(-0.6f, 0.6f);
                traffic_let_go(tr, p->w, K.car);
                c->bvel = v3(cosf(a) * 62.0f, 17.0f, -sinf(a) * 62.0f), c->bspin = 8.0f;
                K.flying = K.car, K.flying_t = 0, K.car = -1, K.did = 1;
                if (p->sfx->swish) snd_play(p->sfx->swish, dist_near(p, 160.0f), 0.5f, play_pan_of(p, K.pos), 0);
            }
        }
    }
#undef AT
    if (K.t >= k_act_t[K.act]) {
        if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: act %d done, %d things", K.act, K.did);
        drop(p);
        K.act = A_NONE, K.cool = K.focus ? play_rnd(0.3f, 0.9f) : play_rnd(0.6f, 1.6f);
        if (!K.focus && --K.ramp <= 0) long_walk();
    }
}

/* ---- the frame ---- */
static void walk(Play *p, Vec3 to, int after, f32 dt) {
    const World *w = p->w;
    Vec3 d = v3_sub(to, K.pos);
    f32 want = atan2f(-d.z, d.x), diff = wrap(want - K.yaw);
    K.yaw = wrap(K.yaw + CLAMP(diff, -TURN * dt, TURN * dt));
    f32 go = fabsf(diff) > 1.1f ? 0.35f : 1.0f; /* (turns on the spot, nearly) */
    K.go += CLAMP(go - K.go, -1.5f * dt, 1.5f * dt);
    f32 c0 = cosf(K.ph);
    f32 sw = after ? STEP_RUN : STEP_W;
    K.ph += sw * dt * (0.4f + 0.6f * K.go);
    f32 v = SC * HIP * SWING * sw * fabsf(cosf(K.ph)) * K.go;
    Vec3 f = ahead(K.yaw);
    K.pos.x += f.x * v * dt, K.pos.z += f.z * v * dt;
    if (c0 * cosf(K.ph) <= 0) { /* a foot comes down */
        K.foot = sinf(K.ph) > 0 ? 0 : 1; /* (the one in front) */
        Vec3 at = v3_add(K.pos, v3_add(v3_scale(f, 9.0f), v3_scale(v3(-f.z, 0, f.x), (K.foot ? 5.4f : -5.4f) * SC)));
        if (K.st == K_WALK) {
            thud(p, at, 0.75f);
            smash(p, at, FOOT_R, 1, 25.0f);
            if (v3_dist_xz(p->me, at) < 9.0f && fabsf(p->me.y - K.pos.y) < 6.0f) hit_hero(p, 9.0f, 14.0f);
        } else thud(p, at, 0.4f);
    }
    f32 h = w->sea_level - SUNK, th;
    if (world_terrain(w, K.pos.x, K.pos.z, &th, NULL)) h = MAX(h, th);
    if (K.lane >= 0 && v3_dist_xz(K.pos, w->lane[K.lane]) < 22.0f) h = MAX(h, w->lane[K.lane].y); /* (a bridge) */
    K.pos.y += CLAMP(h - K.pos.y, -14.0f * dt, 14.0f * dt);
}
static int over_sea(const Play *p) { /* out over the water, in or on anything */
    f32 h;
    return fabsf(p->me.y - p->w->sea_level) < FLY_UP && (!world_terrain(p->w, p->me.x, p->me.z, &h, NULL) || h < p->w->sea_level - 1.0f);
}
/* he is up in the air within its fire's reach: it breathes at him (1) */
static int fire_up(Play *p) {
    if (!flying(p) || p->cmb->dead_t > 0 || v3_dist_xz(p->me, K.pos) > FLY_R || p->me.y - K.pos.y > FLY_UP) return 0;
    f32 a = play_rnd(0, 6.2831853f);
    K.at_foe = 0, K.aim = v3_add(p->me, v3(cosf(a) * AIR_OFF, play_rnd(-8.0f, 8.0f), sinf(a) * AIR_OFF));
    act(p, A_FIRE);
    K.at_air = 1;
    return 1;
}
static int sees(const Play *p) {
    if (p->cmb->dead_t > 0 || p->peds->hero_safe || peds_hero_inside() || fabsf(p->me.y - K.pos.y) > (flying(p) ? FLY_UP : 45.0f) || v3_dist_xz(p->me, K.pos) > SEE_R) return 0;
    return world_raycast(p->w, v3_add(K.pos, v3(0, 34.0f * SC, 0)), v3_add(p->me, v3(0, 3.0f, 0))) > 0.95f;
}
static int free_way(const World *w, Vec3 to) { /* no house between: at the height of its hips, both sides */
    Vec3 d = v3_sub(to, K.pos);
    f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f, m = MIN(l, 32.0f), h;
    Vec3 f = v3(d.x / l, 0, d.z / l), s = v3(-f.z, 0, f.x);
    Vec3 e = v3_add(K.pos, v3_scale(f, m));
    if (world_terrain(w, e.x, e.z, &h, NULL) && fabsf(h - K.pos.y) > 14.0f) return 0;
    for (int k = -1; k <= 1; k++) {
        Vec3 a = v3_add(K.pos, v3_add(v3_scale(s, k * 10.0f), v3(0, 13.0f, 0)));
        if (world_raycast(w, a, v3_add(a, v3_scale(f, m))) < 0.98f) return 0;
    }
    return 1;
}
static void shots(Play *p) { /* his bullets and blows */
    Combat *c = p->cmb;
    if (c->nshot != K.last_shot) {
        K.last_shot = c->nshot;
        if (c->weapon != WPN_BAZOOKA && c->weapon != WPN_SLIME)
            for (int k = 0; k <= 12; k++)
                if (kaiju_inside(v3_lerp(c->shot_a, c->shot_b, k / 12.0f), 0.5f)) {
                    hurt(!giga_active() ? 1 : c->weapon == WPN_MINIGUN ? 4 : 12), K.hate += 1.6f, K.by_him = 1; /* (GIGA: bullets as big as he is) */
                    if (TESTENV("BRW_LOGKAIJU") && (giga_active() || K.hp % 20 == 0)) LOG("kaiju: shot, %d left", K.hp);
                    break;
                }
    }
    int melee = c->punch_t > 0 && !p->pl->in_car;
    if (melee && !K.melee && !giga_active() && kaiju_inside(v3_add(p->me, v3(0, 2.0f, 0)), 3.0f)) {
        hurt(1), K.by_him = 1;
        if (p->sfx->punch) snd_play(p->sfx->punch, 0.7f, 0.8f, 0, 0);
    }
    K.melee = (f32)melee;
}
static void pose(void);

void kaiju_update(Play *p, f32 dt) {
    const World *w = p->w;
    Combat *cb = p->cmb;
    if (!w->hf[0].nx || !K.part[0][P_BODY]) return;
    K.clock += dt;
    if (TESTENV("BRW_KAIJU") && K.next == KAIJU_FIRST) K.next = atof(TESTENV("BRW_KAIJU"));
    if (K.clock >= K.next) { /* (one that is still about: no new one) */
        while (K.next <= K.clock) K.next += KAIJU_EVERY;
        if (K.st == K_OFF) {
            if (K.home.y == 0) K.home = find_home(w);
            if (K.home.y < -1e8f) { LOG("kaiju: no deep water off the beach"); K.next = 1e18; return; }
            K.hp = TESTENV("BRW_KAIJU_HP") ? atoi(TESTENV("BRW_KAIJU_HP")) : KAIJU_HP;
            to_sea(p);
            roar(p, 0, 0.85f);
            LOG("kaiju: out in the sea at %.0f %.0f (%.0f away) after %.0f s of play", K.pos.x, K.pos.z, v3_dist_xz(K.pos, p->me), K.clock);
            if (TESTENV("BRW_KAIJU_AT")) { /* test: ashore at x,z */
                float x = 0, z = 0;
                if (sscanf(TESTENV("BRW_KAIJU_AT"), "%f,%f", &x, &z) == 2) {
                    f32 h = 0;
                    world_terrain(w, x, z, &h, NULL);
                    K.pos = v3(x, h, z), K.st = K_WALK, K.cool = 1.0f;
                }
            }
        }
    }
    if (K.wave > 0 && (K.wave += dt) > 0.8f) K.wave = 0;
    if (K.flying >= 0) { /* the car it threw: it blows up where it lands */
        TrafficCar *c = &p->traffic->cars[K.flying];
        K.flying_t += dt;
        if (!c->active || c->hp <= 0) K.flying = -1;
        else if ((K.flying_t > 0.3f && c->boff.y <= 0.01f) || K.flying_t > 3.0f) {
            Vec3 at = v3_add(c->pos, c->boff);
            K.flying = -1;
            traffic_wreck(c);
            smash(p, at, 6.0f, 0, 20.0f);
            if (v3_dist_xz(at, p->me) < 6.0f) hit_hero(p, 7.0f, 12.0f);
        }
    }
    cb->big_r = 0;
    p->peds->giant_r = 0;
    kaijufoe_update(p, dt, K.st == K_WALK, K.pos);
    dung(p, dt);
    housefire_update(dt);
    if (TESTENV("BRW_LOGHOUSES") && p->frame == 30) housefire_check(p->w);
    if (TESTENV("BRW_HOUSEFIRE") && p->frame == 30) { Vec3 q; if (housefire_roof(p->w, (f32)atof(TESTENV("BRW_HOUSEFIRE")), -43.0f, &q)) housefire_light(p->w, q); } /* test: the house at x, -43 */
    if (K.st == K_OFF) return;
    if (TESTENV("BRW_KAIJU_FRONT")) { /* test: always on the ground ahead of him */
        f32 y = p->pl->in_car ? p->pl->car.yaw : p->pl->hero.yaw, h = 0;
        K.pos = v3_add(p->me, v3_scale(ahead(y), 22.0f)), K.st = K_WALK;
        if (world_terrain(w, K.pos.x, K.pos.z, &h, NULL)) K.pos.y = h;
    }
    if (K.st == K_WALK) { /* for everybody with a gun (peds.c) */
        Peds *ps = p->peds;
        ps->giant_at = K.pos, ps->giant_r = 9.0f * SC;
        if (ps->giant_dmg > 0) {
            K.npc_dmg += ps->giant_dmg, ps->giant_dmg = 0;
            int n = (int)K.npc_dmg;
            hurt(n), K.npc_dmg -= (f32)n, K.hate_n += (f32)n;
            if (K.foe_t <= 0 || K.foe < 0 || !can_take(ps, K.foe)) K.foe = ps->giant_by, K.foe_t = 12.0f;
        }
        K.foe_t -= dt;
    }
    K.hurt_t -= dt;
    cb->big_at = v3_add(K.pos, v3(0, K.st == K_SEA || K.st == K_WADE ? SUNK + 14.0f : 26.0f, 0)), cb->big_r = K.st == K_DYING ? 0 : 9.0f * SC;
    cb->big_top = v3_add(K.pos, v3(0, 31.0f * SC, 0));
    Vec3 look = v3_sub(K.pos, p->eye);
    cb->big_look = (look.x * p->cam_fwd.x + look.z * p->cam_fwd.z) / (sqrtf(look.x * look.x + look.z * look.z) + 1e-3f);
    shots(p);
    f32 d = v3_dist_xz(K.pos, p->me);
    if (K.hp <= 0 && K.st != K_DYING) {
        drop(p);
        K.act = A_NONE, K.st = K_DYING, K.t = 0;
        roar(p, 0, 0.7f);
        LOG("kaiju: beaten at %.0f %.0f after %.0f s of play", K.pos.x, K.pos.z, K.clock);
        snprintf(cb->msg, sizeof cb->msg, T("[DRAGON][STAR] YOU DEFEATED THE BRICKOSAURUS! [GOLD] %d"), KAIJU_GOLD);
        cb->msg_t = 6.0f, p->sfx->hurra_t = 3.0f;
    }
    if (K.st == K_DYING) {
        f32 was = K.t;
        K.t += dt;
        if (was < 1.6f && K.t >= 1.6f) { /* it falls on its nose */
            thud(p, K.pos, 1.6f);
            smash(p, v3_add(K.pos, v3_scale(ahead(K.yaw), 34.0f)), 22.0f, 1, 30.0f);
            Vec3 g = d < 70.0f ? v3_lerp(p->me, K.pos, 0.3f) : K.pos;
            GroundHit gh;
            Vec3 mid = v3(g.x, K.pos.y + COIN_R(KAIJU_GOLD) + 1.0f, g.z), pn;
            if (world_push_sphere(w, &mid, COIN_R(KAIJU_GOLD), 0.7f, &pn)) g.x = mid.x, g.z = mid.z; /* (not half in a house) */
            g.y = world_ground(w, g.x, g.z, K.pos.y + 12.0f, &gh) ? MAX(gh.y, w->sea_level) : w->sea_level; /* (on the ground, however high up he is) */
            combat_drop_gold(cb, g, KAIJU_GOLD);
            LOG("kaiju: its gold at %.0f %.1f %.0f", g.x, g.y, g.z);
        }
        if (K.t > 3.0f) K.sink = (K.t - 3.0f) * 9.0f;
        if (K.t > 6.0f) K.st = K_OFF;
        pose();
        return;
    }
    if (!g_nway && !g_way_done) g_way_done = 1, town_ways(w);
    if (K.st == K_SEA) {
        K.pos = K.home, K.pos.y += 0.7f * sinf((f32)K.clock * 0.8f);
        K.yaw += 0.05f * sinf((f32)K.clock * 0.23f) * dt;
        if ((K.grumble -= dt) <= 0) { K.grumble = play_rnd(25.0f, 45.0f); if (d < 330.0f) roar(p, 1, 0.75f); }
        int wake = K.by_him || (K.wait -= dt) <= 0; /* only he wakes it, never the others (the wait: a test) */
        if (d < WAKE_R && (p->pl->swimming || flying(p) || over_sea(p))) wake = 1;
        if (wake) {
            K.st = K_WADE, K.lane = nearest(w, v3(-1174.0f, 0, -280.0f)), K.prev = -1, K.stuck = 0;
            act(p, A_ROAR);
            snprintf(cb->msg, sizeof cb->msg, "%s", T("[DRAGON][SKULL] THE BRICKOSAURUS IS COMING!"));
            cb->msg_t = 5.0f;
            LOG("kaiju: awake, %.0f from him%s", d, flying(p) && d < WAKE_R ? " (he flies)" : K.wait <= 0 ? " (by itself)" : "");
        }
        pose();
        return;
    }
    /* awake */
    if ((K.fear_t -= dt) <= 0) { /* everybody runs */
        K.fear_t = 0.7f;
        for (int i = 0; i < MAX_STREET; i++) if (peds_calm_walker(p->peds, i) && v3_dist2_xz(p->peds->p[i].a.pos, K.pos) < 75.0f * 75.0f) p->peds->p[i].flee_t = play_rnd(5.0f, 8.0f);
    }
    K.hunt -= dt, K.bored -= dt;
    focus_update(p, dt);
    if (K.st == K_WALK && !K.focus) {
        if (K.calm > 0) K.calm -= dt;
        else if (K.ramp <= 0) K.ramp = (K.been ? 4 : 3) + (int)play_rnd(0, K.been ? 3.99f : 1.99f), K.ramp_t = K.been ? 34.0f : 20.0f; /* stops, and does a lot */
        else if ((K.ramp_t -= dt) <= 0 && !K.act) long_walk();
    }
    if (K.st == K_WALK && !K.been && g_nway && v3_dist_xz(K.pos, g_mid) < MID_R) K.been = 1, K.calm = 0, LOG("kaiju: in the middle of the town, %.0f s after it came", K.clock - K.came);
    if (K.st == K_WALK && K.calm <= 0 && K.bored <= 0 && K.hunt <= 0 && sees(p)) K.hunt = HUNT_T, K.bored = HUNT_T + BORED_T;
    if (K.act) {
        K.go = MAX(0.0f, K.go - 2.0f * dt);
        if (K.act == A_FIRE || K.act == A_CAR || K.act == A_PED || K.act == A_SPIT) {
            Vec3 q = K.act == A_FIRE ? K.aim : K.act == A_CAR ? (K.car >= 0 ? p->traffic->cars[K.car].pos : K.aim) : K.ped >= 0 ? p->peds->p[K.ped].a.pos : K.aim;
            if (K.t < 0.8f || K.act == A_FIRE) K.yaw = wrap(K.yaw + CLAMP(wrap(atan2f(-(q.z - K.pos.z), q.x - K.pos.x) - K.yaw), -TURN * dt, TURN * dt));
        }
        act_update(p, dt);
        pose();
        return;
    }
    Vec3 to = K.pos, was = K.pos;
    int after = 0, fcar, fped;
    f32 near = 18.0f;
    Vec3 fat;
    K.foe_no -= dt;
    if (K.st == K_WALK && K.calm <= 0 && K.focus != 1 && K.foe_no <= 0 && foes(p, &fat, &fcar, &fped)) { /* somebody attacks it: at them (round by the road when a house is in the way) */
        if (free_way(w, fat)) after = 1, to = fat, near = 30.0f, d = v3_dist_xz(K.pos, fat);
        else K.foe_no = K.focus ? 1.5f : 6.0f, K.lane = K.focus ? K.lane : -1;
    } else if (K.st == K_WALK && K.hunt > 0) {
        if (K.focus == 1 && !free_way(w, p->me)) ; /* (round by the road) */
        else if (p->cmb->dead_t > 0 || peds_hero_inside() || !free_way(w, p->me)) K.hunt = 0, K.bored = BORED_T, K.lane = -1;
        else after = 1, to = p->me;
    }
    if (!after && K.st == K_WALK && K.ramp > 0 && !K.focus) {
        static int one;
        if ((K.prey_t -= dt) <= 0) K.prey_t = 0.5f, one = find_prey(p);
        if (one) after = 1, to = K.prey, near = 22.0f, d = v3_dist_xz(K.pos, to), K.lane = -1;
    }
    if (!after) {
        if (K.lane < 0) K.lane = nearest(w, K.pos), K.prev = -1;
        if (K.lane < 0) return;
        if (v3_dist_xz(K.pos, w->lane[K.lane]) < 9.0f) { /* on to the next piece of road */
            int n = next_sample(w, K.lane, K.prev);
            K.prev = K.lane;
            if (n >= 0) K.lane = n;
            if (K.st == K_WADE) K.st = K_WALK, K.cool = 0.5f, K.calm = 15.0f, K.came = K.clock;
        }
        to = w->lane[K.lane];
    }
    if (!after || d > near) walk(p, to, after, dt);
    else { /* turns to them where it stands */
        K.go = MAX(0.0f, K.go - 2.0f * dt);
        K.yaw = wrap(K.yaw + CLAMP(wrap(atan2f(-(to.z - K.pos.z), to.x - K.pos.x) - K.yaw), -TURN * dt, TURN * dt));
    }
    K.stuck = v3_dist2_xz(was, K.pos) < 1e-6f ? K.stuck + dt : 0;
    if (K.st == K_WADE && K.pos.y > w->sea_level - 3.0f) K.st = K_WALK, K.cool = 0.5f, K.calm = 15.0f, K.came = K.clock, LOG("kaiju: ashore at %.0f %.0f", K.pos.x, K.pos.z);
    if (K.st == K_WADE && (K.cool -= dt) <= 0) K.cool = 0.6f, fire_up(p); /* (still in the water) */
    if (K.st == K_WALK && (K.cool -= dt) <= 0 && (K.calm <= 0 || TESTENV("BRW_KAIJU_ACT"))) { K.cool = 0.6f; if (K.hunt <= 0 || play_rnd(0, 1) > 0.7f || !fire_up(p)) think(p); }
    if (TESTENV("BRW_LOGKAIJU") && p->frame % 120 == 0) LOG("kaiju: at %.0f %.1f %.0f, state %d, lane %d, hunt %.1f, hp %d, %.0f from him", K.pos.x, K.pos.y, K.pos.z, K.st, K.lane, K.hunt, K.hp, d);
    pose();
}

/* ---- the drawing ---- */
static Mat4 joint(const Mat4 *m, Vec3 at, f32 rz, f32 ry) { /* rz > 0: its front up */
    f32 c = cosf(rz), s = sinf(rz);
    Mat4 t = m4_translate(at), y = m4_rot_y(ry), z = {{c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    Mat4 a = m4_mul(m, &t), b = m4_mul(&a, &y);
    return m4_mul(&b, &z);
}
static Mat4 stand(f32 sink, f32 yaw) { /* where it stands, and its size */
    Mat4 m = yaw_matrix(v3(K.pos.x, K.pos.y - sink, K.pos.z), yaw);
    for (int i = 0; i < 12; i++) if ((i & 3) != 3) m.m[i] *= SC;
    return m;
}
static void pose(void) {
    f32 t = K.t, lean = -0.05f, spin = 0, neck = 0.06f * sinf((f32)K.clock * 0.9f), jaw_ = 0.12f + 0.05f * sinf((f32)K.clock * 1.7f), armr = 0.12f * sinf(K.ph), arml = -armr, turn = 0.25f * sinf((f32)K.clock * 0.5f), lift = 0, legs = K.go > 0.02f ? K.go : 0;
    f32 sq = K.act == A_SQUAT ? ease(t / 0.7f) * ease((4.5f - t) / 0.8f) : 0; /* down on its haunches */
    f32 fall = 0, dn_ = -0.62f; /* dn_: the head down while it breathes fire - or up at somebody in the air */
    if (K.aim.y > K.pos.y + 30.0f) dn_ = CLAMP(atan2f(K.aim.y - K.pos.y - 38.0f * SC, v3_dist_xz(K.aim, K.pos) + 1.0f), -0.62f, 0.7f);
    if (K.st == K_DYING) fall = -1.45f * ease((t - 0.5f) / 1.1f) * ease((t - 0.5f) / 1.1f), jaw_ = 0.6f;
    switch (K.act) {
    case A_ROAR: { f32 k = ease(t / 0.5f) * ease((2.8f - t) / 0.5f); neck += 0.55f * k, jaw_ += 0.65f * k, lean += 0.12f * k, armr += 0.6f * k, arml += 0.6f * k, turn += 0.06f * k * sinf(t * 23.0f); break; }
    case A_FIRE: { f32 k = ease((t - 0.7f) / 0.4f) * ease((4.0f - t) / 0.5f), b = ease(t / 0.6f) * (1 - ease((t - 0.7f) / 0.3f)); neck += 0.5f * b + dn_ * k, jaw_ += 0.3f * b + 0.6f * k, lean += 0.1f * b - 0.12f * k, turn *= 1 - k; break; }
    case A_PED: case A_SPIT: case A_CAR: {
        f32 dn = ease(t / 0.8f) * (1 - ease((t - 0.8f) / 0.8f)), up = ease((t - 0.8f) / 0.8f), end = K.act == A_SPIT ? 2.2f : 2.05f, th = ease((t - end) / 0.15f), off = 1 - ease((t - end - 0.2f) / 0.4f);
        lean -= 0.75f * dn, neck -= 0.2f * dn, armr += (-0.5f * dn + 1.5f * up * (1 - th) - 0.3f * th) * (up > 0 ? off : 1.0f), arml += 0.4f * up * off, turn *= 0.3f;
        if (K.act == A_SPIT && t > 1.9f) { /* chews, and spits */
            f32 k = ease((t - 3.3f) / 0.25f);
            jaw_ = t < 2.3f ? 0.6f : 0.08f + 0.22f * fabsf(sinf(t * 9.0f)) * (1 - k) + 0.7f * k * ease((4.4f - t) / 0.4f), neck += 0.35f * ease((t - 2.4f) / 0.5f) * (1 - k) - 0.15f * k * ease((4.4f - t) / 0.4f);
        }
        break;
    }
    case A_STAMP: { f32 k = ease(t / 0.9f) * (1 - ease((t - 1.0f) / 0.15f)); lift = k, lean += 0.14f * k - 0.12f * (t > 1.1f ? ease((2.0f - t) / 0.7f) : 0), armr += 0.5f * k, arml += 0.5f * k; break; }
    case A_TAIL: spin = 6.2831853f * ease((t - 0.4f) / 1.5f), lean -= 0.16f * ease(t / 0.4f) * ease((2.2f - t) / 0.3f), neck += 0.12f; break;
    case A_SQUAT: { /* it strains, the tail out of the way */
        f32 k = ease((t - 0.8f) / 0.3f) * ease((2.7f - t) / 0.3f);
        lean += 0.16f * sq + 0.025f * k * sinf(t * 38.0f), neck += 0.2f * sq * k, jaw_ += 0.25f * k, armr += 0.7f * sq, arml += 0.7f * sq, turn *= 1 - sq;
        break;
    }
    default: break;
    }
    Mat4 b0 = stand(K.sink, K.yaw + spin), base = joint(&b0, v3(0, 0, 0), fall, 0);
    f32 bob = legs * 0.7f * fabsf(cosf(K.ph)), roll = legs * 0.05f * sinf(K.ph);
    Mat4 bd = joint(&base, v3(-2.0f * sq, HIP * (1.0f - (1.0f - SQUAT) * sq) + bob, 0), lean, roll);
    K.m[P_BODY] = bd;
    K.m[P_HEAD] = joint(&bd, J_HEAD, neck - lean * 0.5f, turn);
    K.m[P_JAW] = joint(&K.m[P_HEAD], J_JAW, -jaw_, 0);
    K.m[P_ARM_L] = joint(&bd, J_ARM(-1), arml, 0.1f);
    K.m[P_ARM_R] = joint(&bd, J_ARM(1), armr, -0.1f);
    for (int s = 0; s < 2; s++) {
        f32 q = K.ph + (s ? 3.14159265f : 0), a = legs * SWING * sinf(q), up = legs * 2.6f * MAX(0.0f, cosf(q));
        if (s && lift > 0) a += 0.75f * lift, up += 5.0f * lift;
        f32 ky = 1.0f - (1.0f - SQUAT) * sq;
        Mat4 *l = &K.m[s ? NPARTS : P_LEG];
        *l = joint(&base, v3(0, HIP * ky + up, (s ? 5.4f : -5.4f) * (1.0f + 0.25f * sq)), a, 0);
        for (int i = 4; i < 7; i++) l->m[i] *= ky;
    }
    Mat4 tm = joint(&bd, J_TAIL, 0.12f - lean - 0.8f * sq, 0.16f * sinf((f32)K.clock * 1.1f) + (K.act == A_TAIL ? -0.3f : 0));
    for (int k = 0; k < 3; k++) {
        K.m[P_TAIL0 + k] = tm;
        tm = joint(&tm, v3(-k_tail_l, -1.2f, 0), k ? -0.08f : -0.02f, 0.24f * sinf((f32)K.clock * 1.1f - 0.9f * (k + 1)) + (K.act == A_TAIL ? -0.3f * ease(t / 0.4f) : 0));
    }
    K.posed = 1;
}

void kaiju_draw(const Play *p) {
    dung_draw(p);
    housefire_draw(p);
    if (K.st == K_OFF || !K.posed || world_planet_hides(p->w, p->eye, K.pos)) return;
    f32 d = v3_dist_xz(K.pos, p->eye);
    if (d > 1000.0f) return;
    if (K.far && d > LOD_FAR && K.st != K_DYING) {
        Mat4 m = stand(0, K.yaw);
        r_draw_model(K.far, &m);
        return;
    }
    int l = LEVELS > 1 && d < LOD_NEAR ? 1 : 0;
    if (TESTENV("BRW_KAIJU_LOD")) l = CLAMP(atoi(TESTENV("BRW_KAIJU_LOD")), 0, LEVELS - 1);
    for (int k = 0; k <= NPARTS; k++) {
        const Model *m = K.part[l][k == NPARTS ? P_LEG : k];
        if (m) r_draw_model(m, &K.m[k]);
    }
    if (K.hurt_t > 0 && K.st != K_DYING && ((int)(K.clock * 16.0) & 1)) { /* struck: it flashes - the same again on top, a little nearer, added to the picture */
        r_blend_add(1);
        for (int n = 0; n < 2; n++)
            for (int k = 0; k <= NPARTS; k++) {
                const Model *m = K.part[l][k == NPARTS ? P_LEG : k];
                Mat4 x = K.m[k];
                Vec3 o = v3(x.m[12], x.m[13], x.m[14]), f = v3_norm(v3_sub(p->eye, o));
                f32 e = 0.12f * (f32)(n + 1);
                x.m[12] += f.x * e, x.m[13] += f.y * e, x.m[14] += f.z * e;
                if (m) r_draw_model(m, &x);
            }
        r_blend_add(0);
    }
    if (K.act == A_SQUAT && K.t > 0.45f && K.t < 3.9f) dung_censor(p, v3_add(rear(), v3(0, 4.5f, 0)), 15.0f);
    if (K.act == A_FIRE && K.t > 1.0f && K.t < 3.6f) { /* the fire: from its mouth down to where it aims */
        Vec3 a = mouth(), q = v3_add(K.aim, v3(0, 1.0f, 0));
        f32 reach = ease((K.t - 1.0f) / 0.35f);
        for (int k = 0; k < 26; k++) {
            f32 u = fmodf((f32)k * 0.381966f + K.t * 1.9f, 1.0f), w = (0.4f + u * 3.0f) * SC * 0.7f;
            Vec3 e = v3_lerp(a, q, u * reach);
            e.x += sinf(k * 5.1f + K.t * 7.0f) * w, e.y += sinf(k * 2.3f + K.t * 13.0f) * w * 0.5f + 0.6f, e.z += cosf(k * 3.7f + K.t * 9.0f) * w;
            combat_fireball(e, (0.6f + 2.4f * u) * (0.65f + 0.5f * fabsf(sinf(k * 1.7f + K.t * 17.0f))));
        }
    }
}
void kaiju_glow(const Play *p) {
    dung_glow(p);
    housefire_glow(p);
    if (K.st == K_OFF || !K.posed || world_planet_hides(p->w, p->eye, K.pos)) return;
    if (K.act == A_FIRE && K.t > 0.3f && K.t < 3.7f) {
        Vec3 a = mouth();
        atmos_oglow(a, 3.0f + 3.0f * ease(K.t), 0.9f, 400.0f);
        if (K.t > 1.0f) atmos_oglow_line(a, K.aim, 5.0f, 0.7f, 400.0f), atmos_oglow(K.aim, 11.0f, 0.8f, 400.0f);
    }
    for (int s = -1; s <= 1 && K.st != K_DYING; s += 2) atmos_yglow(m4_point(&K.m[P_HEAD], v3(5.8f, 4.0f, s * 2.4f)), 1.7f, 0.8f, 700.0f); /* its eyes */
    if (K.wave > 0) /* the stamp's ring runs out over the ground */
        for (int k = 0; k < 14; k++) {
            f32 a = k * 0.4488f, r = STAMP_R * MIN(1.0f, K.wave / 0.45f);
            atmos_oglow(v3(K.pos.x + cosf(a) * r, K.pos.y + 1.0f, K.pos.z + sinf(a) * r), 4.0f, 0.7f * (1.0f - K.wave / 0.8f), 200.0f);
        }
}
void kaiju_hud(const Play *p, int sw, int sh, f32 sc) {
    (void)sh;
    if (!awake() || v3_dist_xz(K.pos, p->me) > giga_far(170.0f)) return;
    f32 bw = MIN(sw * 0.4f, 200.0f * sc), bh = 6.0f * sc, x = (sw - bw) * 0.5f, y = (p->cmb->msg_t > 0 ? 96.0f : 54.0f) * sc, k = CLAMP((f32)K.hp / (f32)KAIJU_HP, 0.0f, 1.0f);
    icon_text_draw("[DRAGON]", x - 14.0f * sc, y - 2.0f * sc, sc, 0xffffffff);
    r_quad2d(x - sc, y - sc, bw + 2 * sc, bh + 2 * sc, 0, 0, 0, 0, 0, 0x000000c0);
    r_quad2d(x, y, bw * k, bh, 0, 0, 0, 0, 0, K.hurt_t > 0 ? 0xffffffff : 0x4E9A4Aff);
}
