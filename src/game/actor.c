#include "actor.h"
#include "../platform/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../render/render.h"
#include "../asset/meshbuild.h"

/* Movement modelled on the Quake/Source player physics (sv_friction, sv_accelerate,
 * sv_airaccelerate, sv_stopspeed): snappy ground control, a little air steering. */
#define WALK_SPEED 15.0f
#define RUN_SPEED 27.0f
#define FRICTION 6.0f
#define STOP_SPEED 5.0f
#define ACCEL 10.0f
#define AIR_ACCEL 10.0f
#define AIR_WISH_CAP 2.5f
#define GRAVITY 45.0f
#define JUMP_SPEED 15.0f
#define BODY_R 1.1f
#define JET_UP 17.0f    /* the jetpack: climbing */
#define JET_SINK 13.0f  /* let go: never faster down than this */
#define JET_SPEED 27.0f /* over the ground (1.6 x with run held) */
#define ARM_FWD 1.55f /* shoulder swing that points the right arm straight ahead */

static u32 g_rng = 99;
static f32 frand(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return (f32)(g_rng & 0xffff) / 65535.0f;
}

/* round 69: while peds_init builds its ~90 figure kinds, the same figure file (rr1, guy1 ...) is loaded once and shared
 * (model + skeleton are read-only; anything that changes one copies it first - own_tex). ~30 KB per kind before. */
static Arena *g_share;
static struct { const char *rel; Model *m; Skeleton *s; } g_shared[8];
static int g_nshared;
void actor_share(Arena *ar) { g_share = ar, g_nshared = 0; }

int actor_init(Actor *a, Arena *ar, const char *root, const char *model_rel, const char *face) {
    memset(a, 0, sizeof *a);
    int si = -1;
    if (g_share && ar == g_share)
        for (int i = 0; i < g_nshared; i++)
            if (!strcmp(g_shared[i].rel, model_rel)) si = i;
    char sp[128];
    snprintf(sp, sizeof sp, "%.*s.brs", (int)strlen(model_rel) - 4, model_rel);
    if (si >= 0) {
        a->model = g_shared[si].m;
        a->skel = g_shared[si].s;
    } else {
        a->model = model_load(ar, root, model_rel);
        a->skel = skel_load(ar, root, sp);
        if (g_share && ar == g_share && a->model && a->skel && g_nshared < 8)
            g_shared[g_nshared].rel = a->model->name, g_shared[g_nshared].m = a->model, g_shared[g_nshared++].s = a->skel;
    }
    if (!a->model || !a->skel) return 0;
    const Skeleton *s = a->skel;
    a->b_root = 0;
    a->b_thigh[0] = skel_find_bone(s, "l_th");
    a->b_thigh[1] = skel_find_bone(s, "r_th");
    a->b_knee[0] = skel_find_bone(s, "l_kn");
    a->b_knee[1] = skel_find_bone(s, "r_kn");
    a->b_hide = skel_find_bone(s, "manrr1") >= 0 ? skel_find_bone(s, "object02") : -1; /* (rr1 only) */
    a->b_head = a->b_hide >= 0 ? skel_find_bone(s, "helmetrr") : -1;
    a->b_helmet_face = a->b_hide >= 0 ? skel_find_bone(s, "face01") : -1;
    a->b_shoulder[0] = skel_find_bone(s, "l_sh");
    a->b_shoulder[1] = skel_find_bone(s, "r_sh");
    a->b_elbow[0] = skel_find_bone(s, "l_el");
    a->b_elbow[1] = skel_find_bone(s, "r_el");
    a->b_wrist[0] = skel_find_bone(s, "l_wr");
    a->b_wrist[1] = skel_find_bone(s, "r_wr");
    a->b_waist = skel_find_bone(s, "waist");
    a->b_upright[0] = a->b_waist;
    a->b_upright[1] = skel_find_bone(s, "chest");
    a->b_upright[2] = skel_find_bone(s, "neck");
    a->b_upright[3] = skel_find_bone(s, "dummy");
    a->hip_height = s->bones[0].pos[1]; /* root height above the feet in the bind pose */
    { /* leg bones (stretched by the "jump" power-up) */
        static const char *legs[] = {"l_th", "r_th", "l_kn", "r_kn", "l_an", "r_an", "l_ba", "r_ba", "l_to", "r_to", "l_leg", "rt_leg", "r_leg"};
        for (int b = 0; b < s->nbones && b < 64; b++)
            for (int k = 0; k < (int)(sizeof legs / sizeof legs[0]); k++)
                if (!strncmp(s->bones[b].name, legs[k], strlen(legs[k]))) a->leg_mask |= 1ull << b;
    }
    /* face materials: <prefix>dflt / angry / happy / blink */
    static const char *suffix[EXPR_COUNT] = {"dflt", "angry", "happy", "blink"};
    a->face_mat = -1;
    for (int e = 0; e < EXPR_COUNT; e++)
        for (int i = 0; i < a->model->h->nmats; i++) {
            const char *t = a->model->mats[i].tex, *slash = strrchr(t, '/');
            char want[24];
            snprintf(want, sizeof want, "%s%s.brt", face, suffix[e]);
            if (slash && !strcmp(slash + 1, want)) {
                a->face_tex[e] = a->model->tex[i];
                if (e == EXPR_DEFAULT) a->face_mat = i;
            }
        }
    a->expr_timer = 2.0f;
    a->blink_timer = 3.0f;
    return 1;
}

/* the co-author's idea: faces flip between extreme moods (grumpy most of the time,
 * then suddenly super happy, and back), plus blinking. */
static void update_face(Actor *a, f32 dt) {
    a->expr_timer -= dt;
    a->blink_timer -= dt;
    if (a->expr_timer <= 0) {
        a->expr = (a->expr == EXPR_ANGRY) ? (frand() < 0.5f ? EXPR_HAPPY : EXPR_DEFAULT) : EXPR_ANGRY;
        a->expr_timer = a->expr == EXPR_ANGRY ? 2.0f + 3.0f * frand() : 0.6f + 1.0f * frand();
    }
    if (a->blink_timer <= -0.15f) a->blink_timer = 2.0f + 3.0f * frand();
}

static void accelerate(Vec3 *vel, Vec3 dir, f32 wish, f32 accel, f32 dt) {
    f32 add = wish - v3_dot(*vel, dir);
    if (add <= 0) return;
    f32 acc = MIN(accel * dt * wish, add);
    *vel = v3_add(*vel, v3_scale(dir, acc));
}

#define CLIMB_SPEED 12.0f
#define LADDER_GAP 1.4f /* how far in front of the rungs the climber hangs */

/* ladders: walk into one to grab it, forward climbs up, back climbs down, jump lets go */
static int ladder_update(Actor *a, const World *w, f32 mx, f32 mz, int jump, f32 dt) {
    if (!a->on_ladder) {
        if (mx * mx + mz * mz < 0.25f) return 0;
        for (int i = 0; i < w->nlad; i++) {
            Vec3 b = w->lad_bot[i], t = w->lad_top[i], o = w->lad_out[i];
            if (mx * -o.x + mz * -o.z < 0.6f) continue; /* must walk towards the rungs */
            if (a->pos.y > t.y - 1.0f) continue; /* already up there (just climbed off the top) */
            f32 k = CLAMP((a->pos.y + 0.5f - b.y) / (t.y - b.y), 0.0f, 0.95f);
            Vec3 p = v3_add(v3_lerp(b, t, k), v3_scale(o, LADDER_GAP));
            f32 dx = a->pos.x - p.x, dz = a->pos.z - p.z;
            f32 depth = fabsf(dx * o.x + dz * o.z), side = fabsf(-dx * o.z + dz * o.x); /* (out from the rungs / across) */
            if (TESTENV("BRW_LADDBG") && depth < 6 && side < 10) LOG("ladder %d: depth %.2f side %.2f dy %.2f (hw %.1f)", i, depth, side, a->pos.y - p.y, w->lad_hw[i]);
            if (depth > 2.4f || side > MAX(2.4f, w->lad_hw[i] + 1.0f) || fabsf(a->pos.y - p.y) > 3.0f) continue;
            a->on_ladder = i + 1;
            a->ladder_t = k;
            break;
        }
        for (int i = 0; i < w->nlad && !a->on_ladder; i++) { /* 16-12: the dungeon's ladder - from the top, over the edge, down */
            if (w->lad_down[i] != 1) continue; /* (19-12: 2 = the pyramid's pit ladder - not from behind: a wall) */
            Vec3 b = w->lad_bot[i], t = w->lad_top[i], o = w->lad_out[i];
            if (mx * o.x + mz * o.z < 0.5f || a->pos.y < t.y - 4.5f || a->pos.y > t.y + 1.0f) continue; /* (walking over the edge) */
            f32 dx = a->pos.x - t.x, dz = a->pos.z - t.z;
            f32 depth = -(dx * o.x + dz * o.z), side = fabsf(-dx * o.z + dz * o.x); /* (behind the rungs, on the ground) */
            if (depth < -1.0f || depth > 3.0f || side > 2.0f) continue;
            a->on_ladder = i + 1;
            a->ladder_t = CLAMP((a->pos.y + 0.5f - b.y) / (t.y - b.y), 0.0f, 0.95f);
        }
        if (!a->on_ladder) return 0;
    }
    int i = a->on_ladder - 1;
    Vec3 b = w->lad_bot[i], t = w->lad_top[i], o = w->lad_out[i];
    f32 len = v3_len(v3_sub(t, b)) + 1e-3f;
    f32 climb = mx * -o.x + mz * -o.z; /* stick towards the ladder = up */
    if (w->lad_down[i] == 2) climb = -climb; /* 19-12: the pyramid's pit ladder - walking at it goes DOWN into the pit */
    if (w->lad_down[i] && TESTENV("BRW_TEST_LADDOWN")) climb = -1.0f; /* (test: down the dungeon's ladder) */
    a->ladder_t += climb * CLIMB_SPEED * dt / len;
    a->yaw = atan2f(o.z, -o.x); /* face the rungs */
    a->vel = v3(0, 0, 0);
    a->speed = fabsf(climb) * 9.0f; /* legs move while climbing */
    if (jump || a->ladder_t < 0.0f) { /* let go / back at the bottom */
        a->on_ladder = 0;
        a->ladder_t = 0;
        a->pos = v3_add(a->pos, v3_scale(o, 1.0f));
        a->on_ground = 0;
        return 1;
    }
    if (a->ladder_t >= 1.0f && w->lad_down[i] == 2) { /* 19-12: back up out of the pit - off in front of it, onto the floor */
        a->on_ladder = 0;
        Vec3 q = v3_add(t, v3_scale(o, 6.0f));
        GroundHit g;
        a->pos = world_ground(w, q.x, q.z, t.y + 1.0f, &g) ? v3(q.x, g.y + 0.1f, q.z) : q;
        a->vel = v3(0, 0, 0);
        a->on_ground = 0;
        return 1;
    }
    if (a->ladder_t >= 1.0f) { /* over the top onto the platform / into the crow's nest */
        a->on_ladder = 0;
        a->pos = v3_add(t, v3_add(v3_scale(o, -2.2f), v3(0, 0.6f, 0)));
        for (f32 back = 0.8f; back < 5.0f; back += 0.6f) { /* the first floor behind the top rung */
            Vec3 q = v3_add(t, v3_scale(o, -back));
            GroundHit g;
            if (world_ground(w, q.x, q.z, t.y + 4.0f, &g) && g.y > t.y - 7.0f) {
                a->pos = v3(q.x, g.y + 0.1f, q.z);
                break;
            }
        }
        a->vel = v3(0, 0, 0);
        a->on_ground = 0;
        return 1;
    }
    a->pos = v3_add(v3_lerp(b, t, a->ladder_t), v3_scale(o, LADDER_GAP));
    a->on_ground = 1;
    return 1;
}

double g_actor_upd_t; int g_actor_upd_n; /* (test profile: time and calls in actor_update) */
static void actor_update_(Actor *a, const World *w, f32 mx, f32 mz, int run, int jump, f32 dt);
void actor_update(Actor *a, const World *w, f32 mx, f32 mz, int run, int jump, f32 dt) {
    static int prof = -1;
    if (prof < 0) prof = plat_getenv("BRW_SHOT") != NULL; /* (the timing only in test runs: two clock reads a figure) */
    if (!prof) { actor_update_(a, w, mx, mz, run, jump, dt); return; }
    double t0 = plat_time();
    actor_update_(a, w, mx, mz, run, jump, dt);
    g_actor_upd_t += plat_time() - t0, g_actor_upd_n++;
}
static void actor_update_(Actor *a, const World *w, f32 mx, f32 mz, int run, int jump, f32 dt) {
    if (w->nlad && ladder_update(a, w, mx, mz, jump, dt)) {
        actor_animate(a, dt);
        return;
    }
    f32 len = sqrtf(mx * mx + mz * mz);
    /* 18-12 (speed, the 3DS: ~77 us a figure, mostly the wall and ground tests): standing still on the ground - the dancers, the
     * shop people, a crowd - needs no tests; once every 0.5 s they are done anyway (pushed, the ground gone) */
    if (a->on_ground && len <= 0.05f && !jump && a->vel.x * a->vel.x + a->vel.z * a->vel.z < 0.01f && fabsf(a->vel.y) < 0.01f) {
        a->idle_t += dt;
        if (a->idle_t < 0.5f) {
            a->vel = v3(0, 0, 0), a->speed = 0;
            actor_animate(a, dt);
            return;
        }
    }
    a->idle_t = 0;
    Vec3 dir = len > 0.05f ? v3(mx / len, 0, mz / len) : v3(0, 0, 0);
    f32 wish = len > 0.05f ? (run ? RUN_SPEED : WALK_SPEED) * MIN(len, 1.0f) : 0.0f;
    if (a->speed_mul > 0) wish *= a->speed_mul;
    if (a->boss_k > 0) wish *= a->boss_k;
    if (a->on_ground) {
        f32 sp = sqrtf(a->vel.x * a->vel.x + a->vel.z * a->vel.z);
        if (sp > 0) { /* friction */
            f32 drop = MAX(sp, STOP_SPEED) * FRICTION * dt, ns = MAX(sp - drop, 0.0f) / sp;
            a->vel.x *= ns;
            a->vel.z *= ns;
        }
        accelerate(&a->vel, dir, wish, ACCEL, dt);
        if (jump) {
            a->vel.y = JUMP_SPEED * (a->jump_mul > 0 ? a->jump_mul : 1.0f);
            a->on_ground = 0;
        }
    } else if (a->jet > 0) { /* flying: steered all the way */
        f32 sp = len > 0.05f ? JET_SPEED * (run ? 1.6f : 1.0f) * MIN(len, 1.0f) : 0.0f, k = MIN(1.0f, 3.0f * dt);
        a->vel.x += (dir.x * sp - a->vel.x) * k, a->vel.z += (dir.z * sp - a->vel.z) * k;
    } else {
        accelerate(&a->vel, dir, MIN(wish, AIR_WISH_CAP), AIR_ACCEL, dt);
    }
    a->speed = sqrtf(a->vel.x * a->vel.x + a->vel.z * a->vel.z);
    if (a->speed > 0.5f) { /* face where we are going */
        f32 want = atan2f(-a->vel.z, a->vel.x), d = want - a->yaw;
        while (d > 3.14159265f) d -= 6.2831853f;
        while (d < -3.14159265f) d += 6.2831853f;
        a->yaw += d * CLAMP(7.0f * dt, 0, 1); /* (12 until round 32: it swung round too fast) */
    }
    a->jetting = a->jet > 0 && jump && !a->on_ground;
    if (a->jetting) {
        f32 up = CLAMP((a->jet - a->pos.y) * 0.5f, -JET_SINK, JET_UP); /* (gently to a stop at the top) */
        if (up > 0 && world_raycast(w, v3_add(a->pos, v3(0, 2.0f, 0)), v3_add(a->pos, v3(0, 5.5f, 0))) < 1.0f) up = 0, a->vel.y = MIN(a->vel.y, 0.0f); /* a ceiling */
        a->vel.y += (up - a->vel.y) * MIN(1.0f, 5.0f * dt);
    } else if (a->jet > 0 && !a->on_ground) a->vel.y = MAX(a->vel.y - GRAVITY * 0.6f * dt, MIN(-JET_SINK, a->vel.y + 60.0f * dt));
    else a->vel.y -= GRAVITY * dt;
    f32 old_y = a->pos.y;
    a->pos = v3_add(a->pos, v3_scale(a->vel, dt));
    Vec3 body = v3_add(a->pos, v3(0, BODY_R + 0.4f, 0)), pn;
    if (world_push_sphere(w, &body, BODY_R, 0.7f, &pn)) {
        a->pos = v3_sub(body, v3(0, BODY_R + 0.4f, 0));
        pn.y = 0;
        f32 l = v3_len(pn);
        if (l > 0) { /* slide along walls: remove the velocity going into them */
            pn = v3_scale(pn, 1.0f / l);
            f32 into = v3_dot(a->vel, pn);
            if (into < 0) a->vel = v3_sub(a->vel, v3_scale(pn, into));
        }
    }
    GroundHit g;
    int was = a->on_ground;
    a->on_ground = 0;
    /* (the probe starts above where he was before this step: falling fast at a low frame rate he moved more than 1.5
     * in one step and went through the floor) */
    if (world_ground(w, a->pos.x, a->pos.z, MAX(a->pos.y, old_y) + 1.5f, &g) && a->pos.y <= g.y + (was ? 0.6f : 0.0f) &&
        a->vel.y <= 0.5f) {
        a->pos.y = g.y;
        a->vel.y = 0;
        a->on_ground = 1;
    }
    actor_animate(a, dt);
}

/* procedural walk cycle on top of the bind pose (also used for figures that are
 * thrown through the air: then on_ground is 0 and the legs spread) */
/* Minifig movement in stop-motion style (round 41, like the brick films):
 *  - a new pose 6 times a second (8 running, 4 standing about), held in between - the figure itself still moves smoothly;
 *    every figure ticks at its own offset, so a crowd does not snap in step
 *  - a stride is four poses: a leg forward, a little hop with the legs together, the other leg forward, a hop - as if a child's
 *    hand moved the figure along. Minifig legs are stiff: they swing from the hips only, the hips waddle (roll), the body
 *    twists a little against the legs, the arms swing wide from the shoulders
 *  - running: leaning forward, bigger swings; in the air: arms up, legs apart; standing: shifting the weight, a hand raised as
 *    if talking, a look round - in a few snappy poses. Aiming and a blow take a new pose at once (the game needs to read them). */
#define ANIM_FPS 6.0f
#define ANIM_FPS_RUN 8.0f
#define ANIM_FPS_IDLE 4.0f
#define STEP_HOP 0.42f     /* how high the hop between two steps is (a figure is ~5 tall) */
static int g_plain;        /* the plain standing pose, no fidgeting (parts are fitted on it) */
/* round 72: dancing to the party music - stop-motion too, but on the music's beat: 4 poses a beat (136 bpm: ~9 a second,
 * fast), a little hop on every off-beat, the head nods on the beat. Moves: 1 arm pumping (one fist up per beat, legs kick),
 * 2 disco point (an arm up across, the other down, swapped every two beats, hips swing), 3 both hands up waving side to side,
 * 4 running man (legs and arms back and forth). */
static void dance_pose(Actor *a) {
    if (a->tick_off == 0) a->tick_off = 0.05f + frand() * 0.9f;
    /* (18-12, speed: each dancer a little off the beat - up to ~50 ms - so they don't all take a new pose, and skin it, in one frame) */
    int tick = (int)floorf(a->dance_beat * 4.0f + a->tick_off * 0.4f), flags = 64 + a->dance;
    if (a->pk_flags == flags && a->pk_tick == tick && a->pk_skel == a->skel && a->pk_hip == a->hip_height) return;
    a->pk_flags = flags, a->pk_tick = tick, a->pk_skel = a->skel, a->pk_hip = a->hip_height;
    int s = tick & 3, n = tick >> 2, odd = n & 1;
    skel_bind(a->skel, a->pose);
    BonePose *p = a->pose;
    Vec3 axis = v3(0, 0, 1), fwd = v3(1, 0, 0), up = v3(0, 1, 0);
    static const f32 hop[4] = {-0.05f, 0.1f, 0.32f, 0.12f}; /* (down on the beat, up in between) */
    f32 sg = odd ? 1.0f : -1.0f, hit = s == 0 ? 1.0f : s == 1 ? 0.6f : 0.2f; /* (the move is strongest on the beat) */
    p[a->b_root].pos = v3(0, a->hip_height + hop[s], 0);
    f32 roll = 0, twist = 0, lean = 0, arm[2] = {0, 0}, side[2] = {0, 0}, leg[2] = {0, 0};
    switch (a->dance) {
    case 1: /* pumping fists */
        arm[odd] = 2.9f - 0.5f * (s == 2), arm[!odd] = 0.5f;
        leg[odd] = 0.45f * hit, leg[!odd] = -0.1f;
        twist = sg * 0.25f, roll = sg * 0.08f;
        break;
    case 2: { /* disco point: up across / down, swapped every two beats */
        int w = (n >> 1) & 1;
        arm[w] = 2.5f, side[w] = 0.45f, arm[!w] = -0.35f, side[!w] = -0.25f;
        twist = (w ? 0.35f : -0.35f) * (s < 2 ? 1.0f : 0.6f), roll = sg * 0.15f;
        leg[0] = sg * 0.2f, leg[1] = -sg * 0.2f;
        break;
    }
    case 3: /* hands up, waving */
        arm[0] = arm[1] = 2.75f, side[0] = side[1] = sg * 0.35f * hit;
        roll = sg * 0.2f, twist = sg * 0.1f;
        break;
    default: /* running man */
        leg[0] = sg * 0.55f, leg[1] = -sg * 0.55f;
        arm[0] = -sg * 0.95f, arm[1] = sg * 0.95f;
        lean = -0.12f, twist = sg * 0.15f;
        break;
    }
    p[a->b_root].rot = q_mul(q_axis_angle(fwd, roll), q_axis_angle(axis, lean));
    for (int i = 0; i < 4; i++)
        if (a->b_upright[i] >= 0) p[a->b_upright[i]].rot = q_identity();
    if (a->b_waist >= 0) p[a->b_waist].rot = q_mul(q_axis_angle(up, twist), q_axis_angle(fwd, -roll * 0.5f));
    if (a->b_upright[2] >= 0) p[a->b_upright[2]].rot = q_axis_angle(axis, s == 0 ? -0.22f : s == 1 ? -0.08f : 0.06f); /* nodding */
    for (int k = 0; k < 2; k++) {
        if (a->b_elbow[k] >= 0) p[a->b_elbow[k]].rot = q_identity();
        if (a->b_wrist[k] >= 0) p[a->b_wrist[k]].rot = q_axis_angle(v3(1, 0, 0), (k ? 1 : -1) * 0.3f * sg);
        if (a->b_shoulder[k] >= 0)
            p[a->b_shoulder[k]].rot = q_mul(q_axis_angle(axis, arm[k]), q_axis_angle(v3(1, 0, 0), (k ? 1.4f : -1.4f) + (k ? side[k] : -side[k])));
        if (a->b_thigh[k] >= 0) p[a->b_thigh[k]].rot = q_mul(p[a->b_thigh[k]].rot, q_axis_angle(axis, leg[k]));
    }
    skel_world(a->skel, a->pose, a->bones);
}

void actor_animate(Actor *a, f32 dt) {
    update_face(a, dt);
    a->anim_time += dt;
    if (a->dance && a->feet_fixed && !a->sit && a->swim <= 0.01f && a->on_ground) { dance_pose(a); return; }
    int by_phase = a->by_phase;
    a->by_phase = 0;
    if (by_phase) a->walk_phase += dt * (a->speed > 0.3f ? MAX(a->speed * 0.5f, 4.5f) : 0.0f);
    /* how big the movements are: full minifig swings already at a stroll (people walk at a third of Redbeard's speed - before,
     * their legs hardly moved); above walking speed: running */
    f32 amt = a->speed < 0.3f ? 0.0f : a->speed < WALK_SPEED ? CLAMP(a->speed / 6.0f, 0.0f, 1.0f) : CLAMP(a->speed / WALK_SPEED, 1.0f, 1.3f);
    if (a->tick_off == 0) a->tick_off = 0.05f + frand() * 0.9f; /* (its own beat) */
    int plain = g_plain || !a->feet_fixed, busy = amt > 0 || !a->on_ground || a->cheer > 0.01f || a->wave > 0.01f || a->punch > 0.01f || a->swim > 0.01f || a->hold2 > 0.01f;
    f32 fps = amt > 1.05f ? ANIM_FPS_RUN : busy ? ANIM_FPS : ANIM_FPS_IDLE;
    int tick = (int)floorf(a->anim_time * fps + a->tick_off), now_ = a->punch > a->held_punch + 0.4f || fabsf(a->aim - a->held_aim) > 0.6f || (amt > 0 && a->held_amt <= 0);
    if (a->arm_in > 0 && a->aim > 0.01f) now_ = 1; /* (eating: no steps) */
    if (now_) a->pk_flags = 0; /* (a blow, the pistol up, the first step: not at the next tick - now) */
    if (tick != a->tick || a->held_time == 0 || now_) { /* a new frame of the stop-motion: take the pose here */
        a->tick = tick;
        if (by_phase) a->held_phase = a->walk_phase, a->step = 1;
        else if (amt > 0) {
            a->step = (a->step + (a->held_amt <= 0 && (a->step & 1) ? 2 : 1)) & 1023; /* (odd: a leg forward - always the first one; even: the hop) */
            a->held_phase = 1.37f + 1.5707963f * (f32)((a->step + 3) & 3);
            a->walk_phase = 1.5707963f * (f32)(a->step + 1) + 0.01f; /* (past a whole pi each time a foot comes down: the footsteps' sound) */
        }
        a->held_amt = amt;
        a->held_time = a->anim_time + 1e-3f;
        a->held_aim = a->aim, a->held_punch = a->punch, a->held_cheer = a->cheer, a->held_wave = a->wave; /* (arms too: in steps) */
        if ((a->look_t -= 1.0f / fps) <= 0) { /* standing about: a look round now and then */
            a->look_t = 1.5f + frand() * 3.5f;
            a->look_to = a->speed < 0.5f && frand() < 0.6f ? (frand() - 0.5f) * 1.3f : 0.0f;
        }
        a->look += (a->look_to - a->look) * 0.55f; /* (in two or three snappy steps) */
    }
    f32 ph = a->held_phase, am = a->held_amt, t = a->held_time;
    int air = !a->on_ground;
    { /* round 68: the pose only changes on a new stop-motion frame (or when these switch) - else bones[] are still right */
        int flags = 1 | (air ? 2 : 0) | (a->swim > 0.01f ? 4 : 0) | (a->sit ? 8 : 0) | (a->sit == 3 ? 32 : 0) | (a->feet_fixed ? 16 : 0);
        if (a->pk_flags == flags && a->pk_tick == a->tick && a->pk_hold2 == a->hold2 && a->pk_hip == a->hip_height && a->pk_skel == a->skel)
            return;
        a->pk_flags = flags, a->pk_tick = a->tick, a->pk_hold2 = a->hold2, a->pk_hip = a->hip_height, a->pk_skel = a->skel;
    }
    skel_bind(a->skel, a->pose);
    BonePose *p = a->pose;
    Vec3 axis = v3(0, 0, 1);  /* the sideways axis: legs and arms swing round it */
    Vec3 fwd = v3(1, 0, 0);   /* the figure looks along +x: rolling round it = waddling */
    Vec3 up = v3(0, 1, 0);
    f32 s1 = sinf(ph), run = CLAMP(am - 1.0f, 0.0f, 0.3f) / 0.3f;
    /* hips: down a little when the legs are apart (stiff legs), up as they pass; rolled onto the foot that carries */
    f32 bob = am < 0.02f ? 0 : -0.05f * MIN(am, 1.0f);
    if (air) bob = 0.15f;
    else if (am > 0.02f && !(a->step & 1) && a->swim <= 0.01f && !a->on_ladder) bob = STEP_HOP * (0.55f + 0.45f * am);
    p[a->b_root].pos = v3(0, a->hip_height + bob, 0);
    f32 roll = s1 * 0.09f * MIN(am, 1.0f), lean = -0.16f * run - (air ? 0.05f : 0.0f);
    p[a->b_root].rot = q_mul(q_axis_angle(fwd, roll), q_axis_angle(axis, lean));
    for (int i = 0; i < 4; i++) /* (the cutscene skeleton's bind pose is mid-gesture: straighten the body) */
        if (a->b_upright[i] >= 0) p[a->b_upright[i]].rot = q_identity();
    if (a->b_waist >= 0) /* the body twists against the legs, and leans the other way of the hips (keeps the head steadier) */
        p[a->b_waist].rot = q_mul(q_axis_angle(up, -s1 * 0.16f * MIN(am, 1.0f)), q_axis_angle(fwd, -roll * 0.6f));
    if (a->b_upright[2] >= 0 && fabsf(a->look) > 0.01f) p[a->b_upright[2]].rot = q_axis_angle(up, a->look); /* the head */
    for (int s = 0; s < 2; s++) { /* arms hang down (they point sideways in bone space) */
        if (a->b_shoulder[s] >= 0) p[a->b_shoulder[s]].rot = q_axis_angle(v3(1, 0, 0), s ? 1.4f : -1.4f);
        if (a->b_elbow[s] >= 0) p[a->b_elbow[s]].rot = q_identity();
        if (a->b_wrist[s] >= 0) p[a->b_wrist[s]].rot = q_identity();
    }
    for (int s = 0; s < 2; s++) {
        f32 leg = sinf(ph + s * 3.14159265f) * (0.62f + 0.25f * run) * MIN(am, 1.15f);
        f32 arm = CLAMP(-leg * (1.25f + 0.2f * run), -1.0f, 1.0f); /* (running: wide, but never up to horizontal) */
        if (air) { leg = s ? 0.55f : -0.45f; arm = 2.4f + 0.2f * s; } /* jumping: legs apart, both arms flung up */
        if (air && a->jet > 0) { leg = s ? -0.12f : -0.35f; arm = -0.45f; } /* flying: legs trailing, arms back */
        if (a->b_thigh[s] >= 0) p[a->b_thigh[s]].rot = q_mul(p[a->b_thigh[s]].rot, q_axis_angle(axis, leg));
        if (a->b_knee[s] >= 0) p[a->b_knee[s]].rot = q_mul(p[a->b_knee[s]].rot, q_axis_angle(axis, run * -0.25f * MAX(0.0f, -cosf(ph + s * 3.14159265f)))); /* (stiff - a hint when running) */
        if (a->b_shoulder[s] >= 0) p[a->b_shoulder[s]].rot = q_mul(q_axis_angle(axis, arm), p[a->b_shoulder[s]].rot);
        if (a->b_wrist[s] >= 0 && am > 0.2f) p[a->b_wrist[s]].rot = q_axis_angle(v3(1, 0, 0), (s ? 1 : -1) * 0.25f * s1); /* hands turn */
    }
    if (am < 0.02f && !air && !a->sit && a->swim <= 0.01f && !plain) { /* standing: a new little act every 6 poses, wiggled from pose to pose */
        u32 h = (u32)(a->tick / 6) * 2654435761u + (u32)(a->tick_off * 65536.0f) * 40503u;
        h ^= h >> 15, h *= 2246822519u, h ^= h >> 13;
        int act = (int)(h % 7u), q = a->tick % 6;
        f32 k = q == 0 || q == 5 ? 0.5f : 1.0f, w = (a->tick & 1) ? 1.0f : -1.0f, roll2 = w * 0.02f, tw = 0, ar[2] = {w * 0.07f, -w * 0.07f}; /* (never quite still) */
        if (act == 1) roll2 = 0.11f * k, tw = 0.2f * k;          /* the weight on one leg, on the other */
        else if (act == 2) roll2 = -0.11f * k, tw = -0.2f * k;
        else if (act == 3) ar[1] = (1.0f + 0.3f * w) * k, tw = 0.12f * k; /* a hand raised: talking */
        else if (act == 4) ar[0] = (0.9f + 0.3f * w) * k, tw = -0.12f * k;
        else if (act == 5) ar[0] = ar[1] = (0.45f + 0.25f * w) * k; /* both */
        if (a->b_waist >= 0) p[a->b_waist].rot = q_mul(q_axis_angle(up, tw), q_axis_angle(fwd, roll2));
        for (int s = 0; s < 2; s++)
            if (a->b_shoulder[s] >= 0) p[a->b_shoulder[s]].rot = q_mul(q_axis_angle(axis, ar[s]), q_axis_angle(v3(1, 0, 0), s ? 1.4f : -1.4f));
    }
    if (a->b_shoulder[1] >= 0 && (a->held_aim > 0.01f || a->held_punch > 0.01f)) { /* right arm forward (aiming, punching) */
        f32 fw = MAX(a->held_aim, a->held_punch) * ARM_FWD;
        p[a->b_shoulder[1]].rot = q_mul(q_axis_angle(axis, fw), q_axis_angle(v3(1, 0, 0), 1.4f));
        if (a->arm_in > 0) p[a->b_shoulder[1]].rot = q_mul(q_axis_angle(up, a->arm_in), p[a->b_shoulder[1]].rot);
    }
    if (a->hold2 > 0.01f) /* round 55h: both hands on the chainsaw's grips - both arms forward, raised with the swing */
        for (int s = 0; s < 2; s++)
            if (a->b_shoulder[s] >= 0)
                p[a->b_shoulder[s]].rot = q_mul(q_axis_angle(axis, a->hold2 * (0.95f + 0.55f * a->held_punch)), q_axis_angle(v3(1, 0, 0), s ? 1.4f : -1.4f));
    if (a->held_cheer > 0.01f) /* both arms up in the air, waving (in stop-motion steps) */
        for (int s = 0; s < 2; s++)
            if (a->b_shoulder[s] >= 0)
                p[a->b_shoulder[s]].rot = q_mul(q_axis_angle(axis, a->held_cheer * (2.7f + 0.3f * sinf(t * 14.0f + s * 2.0f))),
                                                q_axis_angle(v3(1, 0, 0), s ? 1.4f : -1.4f));
    if (a->held_wave > 0.01f && a->b_shoulder[1] >= 0)
        p[a->b_shoulder[1]].rot = q_mul(q_axis_angle(axis, a->held_wave * (2.6f + 0.45f * sinf(t * 11.0f))), q_axis_angle(v3(1, 0, 0), 1.4f));
    if (a->swim > 0.01f) /* crawl: the arms go round one after the other, the legs flutter */
        for (int s = 0; s < 2; s++) {
            f32 sp = t * 4.5f + s * 3.14159265f;
            if (a->b_shoulder[s] >= 0)
                p[a->b_shoulder[s]].rot = q_mul(q_axis_angle(axis, sp), q_axis_angle(v3(1, 0, 0), s ? 1.4f : -1.4f));
            if (a->b_thigh[s] >= 0) p[a->b_thigh[s]].rot = q_axis_angle(axis, sinf(t * 11.0f + s * 3.14159265f) * 0.35f);
            if (a->b_knee[s] >= 0) p[a->b_knee[s]].rot = q_identity();
        }
    if (a->swim > 0.01f || a->sit) p[a->b_root].rot = q_identity();
    if (a->sit == 3) { /* lying on the back (actor_draw_tilted lays him down): straight legs, the arms up under the head */
        for (int s = 0; s < 2; s++) {
            if (a->b_thigh[s] >= 0) p[a->b_thigh[s]].rot = q_identity();
            if (a->b_knee[s] >= 0) p[a->b_knee[s]].rot = q_identity();
            if (a->b_shoulder[s] >= 0) p[a->b_shoulder[s]].rot = q_axis_angle(axis, 2.7f);
        }
    } else if (a->sit) { /* sitting: hips lower, thighs straight forward, shins hanging down */
        p[a->b_root].pos = v3(0, a->hip_height * 0.58f, 0);
        for (int s = 0; s < 2; s++) {
            if (a->b_thigh[s] >= 0) p[a->b_thigh[s]].rot = q_axis_angle(axis, 1.5707963f);
            if (a->b_knee[s] >= 0) p[a->b_knee[s]].rot = a->sit == 2 ? q_identity() : q_axis_angle(axis, -1.5707963f);
        }
    }
    if (a->b_waist >= 0 && am < 0.05f && !air) /* standing: breathing */
        p[a->b_waist].rot = q_mul(p[a->b_waist].rot, q_axis_angle(axis, sinf(t * 2.0f) * 0.03f));
    skel_world(a->skel, a->pose, a->bones);
    if (!a->feet_fixed) { /* first standing pose: put the lowest vertex (the soles) on y = 0 */
        a->hip_height -= model_min_y(a->model, a->bones, a->skel->nbones);
        a->feet_fixed = 1;
        a->pk_flags = 0; /* (the hips moved: take the pose again next time) */
    }
}

const Mat4 *g_actor_mirror;
void actor_draw(Actor *a) { actor_draw_tilted(a, 0.0f, 0.0f); }

void actor_set_head(Actor *a, struct Model *head, const char *face_prefix) {
    if (!head || a->b_head < 0) return;
    char p[96];
    a->head = head;
    snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", face_prefix);
    a->head_tex[0] = texcache_get(p);
    snprintf(p, sizeof p, "menudata/partdb/%s_blink.brt", face_prefix);
    a->head_tex[1] = texcache_get(p);
}

/* p in the space of bone matrix M (general 3x3 inverse: bind matrices may carry a scale) */
static Vec3 m4_inv_point(const Mat4 *M, Vec3 p) {
    const f32 *m = M->m;
    f32 a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
    f32 det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (fabsf(det) < 1e-12f) return v3(0, 0, 0);
    f32 k = 1.0f / det, x = p.x - m[12], y = p.y - m[13], z = p.z - m[14];
    return v3(k * ((e * i - f * h) * x + (c * h - b * i) * y + (b * f - c * e) * z),
              k * ((f * g - d * i) * x + (a * i - c * g) * y + (c * d - a * f) * z),
              k * ((d * h - e * g) * x + (b * g - a * h) * y + (a * e - b * d) * z));
}

static s16 q16(f32 v, int frac) {
    f32 r = v * (f32)(1 << frac);
    return (s16)(r > 32767.0f ? 32767 : r < -32768.0f ? -32768 : (int)(r < 0 ? r - 0.5f : r + 0.5f));
}

/* the actor standing still (its procedural pose, as the game draws it) -> bone matrices */
static const Mat4 *standing_bones(const Actor *a) {
    static Actor t;
    t = *a;
    t.speed = 0;
    t.on_ground = 1;
    t.pk_flags = 0;
    g_plain = 1;
    actor_animate(&t, 0.016f);
    g_plain = 0;
    return t.bones;
}

static int put_head(Actor *a, Arena *ar, const char *root, const char *prefix, const char *face);
int actor_set_driver_head(Actor *a, Arena *ar, const char *root, const char *prefix) { return put_head(a, ar, root, prefix, NULL); }
#define HEAD_UP 0.05f   /* our head sits this much (head space, x 1.5 on the figure) over the bone: a bit of neck between chin and collar */
#define NECK_DOWN 0.15f /* ... and its neck goes this much further down, into the torso */
Model *actor_head_model(Arena *ar, const char *root) { return model_load_head(ar, root, "custom/head.brm", 1.0f, NECK_DOWN); }

int actor_set_head_any(Actor *a, Arena *ar, const char *root, const char *face) {
    if (a->b_head >= 0 && !a->head_hide) { /* (rr1: the usual way) */
        Model *h = actor_head_model(ar, root);
        if (!h) return 0;
        actor_set_head(a, h, face);
        return 1;
    }
    return put_head(a, ar, root, NULL, face);
}

/* prefix: a driver's head (+ hat) from <prefix>pelvis; NULL: our custom/head.brm (it looks along +x, y up = model space) with
 * this face. Placed where the figure's own head is (rr1: where our head sits on the helmet bone). */
static int put_head(Actor *a, Arena *ar, const char *root, const char *prefix, const char *face) {
    int own = -1; /* a walking figure (not rr1): its own head = the bone carrying the face material; hidden with its hair */
    if (a->b_head < 0) {
        int fm = a->face_mat;
        for (int i = 0; fm < 0 && i < a->model->h->nmats; i++)
            if (strstr(a->model->mats[i].tex, "_dflt")) fm = i;
        if (fm < 0) return 0;
        int cnt[MAX_BONES] = {0};
        for (u16 p = 0; p < a->model->h->nparts; p++)
            if (a->model->parts[p].mat == fm)
                for (u32 t = a->model->parts[p].first; t < a->model->parts[p].first + a->model->parts[p].count; t++) {
                    u16 b = a->model->verts[a->model->idx[t]].bone;
                    if (b < MAX_BONES) cnt[b]++;
                }
        for (int b = 0; b < a->skel->nbones && b < MAX_BONES; b++)
            if (cnt[b] && (own < 0 || cnt[b] > cnt[own])) own = b;
        if (own < 0) return 0;
    }
    Model *dm;
    int hb = 0, nb = 1;
    static Mat4 db[MAX_BONES];
    if (prefix) {
        char mp[96], sp[96];
        snprintf(mp, sizeof mp, "gamedata/common/%spelvis.brm", prefix);
        snprintf(sp, sizeof sp, "gamedata/common/%spelvis.brs", prefix);
        dm = model_load(ar, root, mp);
        Skeleton *ds = dm ? skel_load(ar, root, sp) : NULL;
        if (!ds) return 0;
        hb = skel_find_bone(ds, "head");
        if (hb < 0) return 0;
        static BonePose pose[MAX_BONES];
        skel_sample(ds, skel_find_clip(ds, "default"), 0.0f, pose);
        skel_world(ds, pose, db);
        nb = ds->nbones;
    } else {
        dm = actor_head_model(ar, root);
        if (!dm) return 0;
        db[0] = m4_identity();
    }
    /* the head bone's triangles, in the driver's model space */
    const BrmHeader *h = dm->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac);
    u32 nv = h->nverts, ni = 0;
    u16 *map = (u16 *)arena_alloc(ar, sizeof(u16) * nv, 4);
    enum { NECK_N = 10 }; /* round 69: a yellow neck under a racer's head (it floated over the torso) */
    BrmVert *v = (BrmVert *)arena_alloc(ar, sizeof(BrmVert) * (nv + 2 * NECK_N), 32);
    u16 *idx = (u16 *)arena_alloc(ar, sizeof(u16) * (h->nidx + 6 * NECK_N), 32);
    BrmPart *parts = (BrmPart *)arena_alloc(ar, sizeof(BrmPart) * (h->nparts + 1), 4);
    BrmHeader *nh = (BrmHeader *)arena_alloc(ar, sizeof *nh, 8);
    Model *m = (Model *)arena_alloc(ar, sizeof *m, 8);
    if (!map || !v || !idx || !parts || !nh || !m) return 0;
    Vec3 *wp = (Vec3 *)arena_alloc(ar, sizeof(Vec3) * (nv + 2 * NECK_N), 4);
    if (!wp) return 0;
    Vec3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
    for (u32 k = 0; k < nv; k++) {
        map[k] = 0xffff;
        const BrmVert *s = &dm->verts[k];
        wp[k] = m4_point(&db[s->bone < nb ? s->bone : 0], v3(s->pos[0] * ps, s->pos[1] * ps, s->pos[2] * ps));
        if (s->bone == hb) {
            lo = v3(MIN(lo.x, wp[k].x), MIN(lo.y, wp[k].y), MIN(lo.z, wp[k].z));
            hi = v3(MAX(hi.x, wp[k].x), MAX(hi.y, wp[k].y), MAX(hi.z, wp[k].z));
        }
    }
    if (lo.x > hi.x) return 0;
    /* where our own head sits on this figure: the bottom centre of custom/head.brm on the helmet bone (x 1.5), its width
     * (another figure: its own head's vertices) */
    const Mat4 *rb = standing_bones(a);
    Mat4 hbm = rb[own >= 0 ? own : a->b_head];
    Model *ch = own >= 0 ? NULL : a->head ? a->head : actor_head_model(ar, root);
    Vec3 clo = v3(1e9f, 1e9f, 1e9f), chi = v3(-1e9f, -1e9f, -1e9f);
    f32 drop = 0.28f; /* (the driver's neck goes into the torso) */
    if (own >= 0) {
        f32 ops = 1.0f / (f32)(1 << a->model->h->pos_frac);
        for (u32 k = 0; k < a->model->h->nverts; k++) {
            const BrmVert *q0 = &a->model->verts[k];
            if (q0->bone != own) continue;
            Vec3 q = m4_point(&hbm, v3(q0->pos[0] * ops, q0->pos[1] * ops, q0->pos[2] * ops));
            clo = v3(MIN(clo.x, q.x), MIN(clo.y, q.y), MIN(clo.z, q.z));
            chi = v3(MAX(chi.x, q.x), MAX(chi.y, q.y), MAX(chi.z, q.z));
        }
        if (clo.x > chi.x) return 0;
        drop = -HEAD_UP * 1.5f; /* (a little of the neck showing) */
    }
    if (ch) {
        f32 cps = 1.0f / (f32)(1 << ch->h->pos_frac);
        Mat4 sc = {{1.5f, 0, 0, 0, 0, 1.5f, 0, 0, 0, 0, 1.5f, 0, 0, 0, 0, 1}}, hm = m4_mul(&hbm, &sc);
        for (u32 k = 0; k < ch->h->nverts; k++) {
            Vec3 q = m4_point(&hm, v3(ch->verts[k].pos[0] * cps, MAX(0.0f, ch->verts[k].pos[1] * cps), ch->verts[k].pos[2] * cps)); /* (not the neck's stretch down) */
            clo = v3(MIN(clo.x, q.x), MIN(clo.y, q.y), MIN(clo.z, q.z));
            chi = v3(MAX(chi.x, q.x), MAX(chi.y, q.y), MAX(chi.z, q.z));
        }
    }
    /* the driver's head (no hat): its lower part - neck to just under the brim; its width = our head's width */
    Vec3 nlo = v3(1e9f, 0, 1e9f), nhi = v3(-1e9f, 0, -1e9f);
    f32 cut = prefix ? lo.y + (hi.y - lo.y) * 0.35f : hi.y + 1.0f; /* (our head: no hat, its full width) */
    for (u32 k = 0; k < nv; k++)
        if (dm->verts[k].bone == hb && wp[k].y < cut) {
            nlo.x = MIN(nlo.x, wp[k].x); nhi.x = MAX(nhi.x, wp[k].x);
            nlo.z = MIN(nlo.z, wp[k].z); nhi.z = MAX(nhi.z, wp[k].z);
        }
    int ref = ch || own >= 0;
    f32 dw = MAX(nhi.z - nlo.z, 0.01f), cw = ref ? chi.z - clo.z : dw;
    f32 sc = !prefix ? 1.5f : ref ? cw / dw : 1.0f; /* (our head: always 1.5 as on rr1 - all LR figures share a scale) */
    Vec3 dbase = v3((nlo.x + nhi.x) * 0.5f, prefix ? lo.y : lo.y + NECK_DOWN, (nlo.z + nhi.z) * 0.5f);
    if (prefix && ref) { /* round 65: every racer has the same head (1.28 wide, centred on its bone) - measured under the brim, a king's
                          * crown and hair, a helmet's sides made it look 'wider' and the head came out shrunk */
        dw = 1.28f;
        sc = cw / dw;
        dbase = v3(db[hb].m[12], lo.y, db[hb].m[14]);
        drop = -HEAD_UP * 1.5f; /* round 67: the racer head's neck (0..0.2) is as tall as ours (x1.5: 0..0.16) - sunk 0.28 they had no neck */
    }
    Vec3 cbase = ref ? v3((clo.x + chi.x) * 0.5f, clo.y - drop, (clo.z + chi.z) * 0.5f) : v3(hbm.m[12], hbm.m[13], hbm.m[14]);
    if (plat_getenv("BRW_HEADDBG"))
        LOG("driver head %s: bone %d, %.2f..%.2f x %.2f..%.2f y %.2f..%.2f z; lower width %.2f, ours %.2f -> scale %.2f",
            prefix ? prefix : "custom", hb, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z, dw, cw, sc);
    if (!prefix) { /* round 69: our head model's space -> the bone's (a cap sits on it there) */
        Vec3 o = m4_inv_point(&hbm, v3_sub(cbase, v3_scale(dbase, sc)));
        Vec3 ax[3] = {v3(sc, 0, 0), v3(0, sc, 0), v3(0, 0, sc)};
        a->cap_xf = m4_identity();
        for (int c = 0; c < 3; c++) {
            Vec3 e = v3_sub(m4_inv_point(&hbm, v3_add(v3_sub(cbase, v3_scale(dbase, sc)), ax[c])), o);
            a->cap_xf.m[c * 4] = e.x, a->cap_xf.m[c * 4 + 1] = e.y, a->cap_xf.m[c * 4 + 2] = e.z;
        }
        a->cap_xf.m[12] = o.x, a->cap_xf.m[13] = o.y, a->cap_xf.m[14] = o.z;
        a->cap_xf_ok = 1;
    } else a->cap_xf_ok = 0;
    /* -> vertices in the helmet bone's space (bone 0 of a one-bone model) */
    u32 n = 0;
    f32 ext = 0;
    for (u32 k = 0; k < nv; k++) {
        if (dm->verts[k].bone != hb) continue;
        Vec3 q = v3_add(cbase, v3_scale(v3_sub(wp[k], dbase), sc));
        Vec3 l = m4_inv_point(&hbm, q);
        ext = MAX(ext, MAX(fabsf(l.x), MAX(fabsf(l.y), fabsf(l.z))));
        v[n] = dm->verts[k];
        v[n].bone = 0;
        map[k] = (u16)n;
        wp[n] = l;
        n++;
    }
    u32 neck0 = n; /* (the neck's vertices start here) */
    int neck = prefix && ref && plat_getenv("BRW_NONECK") == NULL;
    if (neck) { /* a yellow pipe from inside the torso up into the head's own neck stub: our head's width x 0.27 radius */
        f32 r = cw * 0.27f, y0 = clo.y - 0.45f, y1 = clo.y + 0.12f * sc;
        Vec3 c = v3((clo.x + chi.x) * 0.5f, 0, (clo.z + chi.z) * 0.5f);
        for (int k = 0; k < NECK_N; k++) {
            f32 an = 6.2831853f * (f32)k / NECK_N, ca = cosf(an), sa = sinf(an);
            u8 sh = (u8)(150 + 70 * (0.5f + 0.5f * ca)); /* (baked light from +x, the face side) */
            for (int e = 0; e < 2; e++) {
                Vec3 l = m4_inv_point(&hbm, v3(c.x + ca * r, e ? y1 : y0, c.z + sa * r));
                ext = MAX(ext, MAX(fabsf(l.x), MAX(fabsf(l.y), fabsf(l.z))));
                BrmVert *q = &v[n];
                memset(q, 0, sizeof *q);
                q->rgba[0] = (u8)(sh * 0xF2 / 255), q->rgba[1] = (u8)(sh * 0xCD / 255), q->rgba[2] = (u8)(sh * 0x37 / 255), q->rgba[3] = 255;
                wp[n] = l;
                n++;
            }
        }
    }
    int pf = 0;
    while (pf < 14 && ext * (f32)(1 << (pf + 1)) < 32000.0f) pf++;
    for (u32 k = 0; k < n; k++) { v[k].pos[0] = q16(wp[k].x, pf); v[k].pos[1] = q16(wp[k].y, pf); v[k].pos[2] = q16(wp[k].z, pf); }
    u16 np = 0;
    for (u16 p = 0; p < h->nparts; p++) {
        const BrmPart *sp0 = &dm->parts[p];
        u32 first = ni;
        for (u32 t = sp0->first; t + 2 < sp0->first + sp0->count; t += 3) {
            u16 a0 = map[dm->idx[t]], a1 = map[dm->idx[t + 1]], a2 = map[dm->idx[t + 2]];
            if (a0 == 0xffff || a1 == 0xffff || a2 == 0xffff) continue;
            idx[ni++] = a0; idx[ni++] = a1; idx[ni++] = a2;
        }
        if (ni > first) { parts[np] = *sp0; parts[np].first = first; parts[np].count = ni - first; parts[np].bone = 0; np++; }
    }
    if (!ni) return 0;
    BrmMat *mats = NULL;
    u32 *tex = NULL;
    if (neck) { /* one more material: untextured (vertex colour) */
        mats = (BrmMat *)arena_alloc(ar, sizeof(BrmMat) * (h->nmats + 1), 4);
        tex = (u32 *)arena_alloc(ar, sizeof(u32) * (h->nmats + 1), 4);
        if (mats && tex) {
            memcpy(mats, dm->mats, sizeof(BrmMat) * h->nmats);
            memcpy(tex, dm->tex, sizeof(u32) * h->nmats);
            memset(&mats[h->nmats], 0, sizeof(BrmMat));
            memcpy(mats[h->nmats].tex, "neck", 5);
            mats[h->nmats].rgba[0] = mats[h->nmats].rgba[1] = mats[h->nmats].rgba[2] = mats[h->nmats].rgba[3] = 255;
            tex[h->nmats] = 0;
            u32 first = ni;
            for (int k = 0; k < NECK_N; k++) {
                u16 a0 = (u16)(neck0 + 2 * k), b0 = (u16)(neck0 + 2 * ((k + 1) % NECK_N));
                idx[ni++] = a0, idx[ni++] = (u16)(a0 + 1), idx[ni++] = b0; /* (both windings: the renderer may cull) */
                idx[ni++] = b0, idx[ni++] = (u16)(a0 + 1), idx[ni++] = (u16)(b0 + 1);
            }
            memset(&parts[np], 0, sizeof parts[np]);
            parts[np].mat = h->nmats, parts[np].first = first, parts[np].count = ni - first;
            np++;
        } else neck = 0;
    }
    if (!neck) n = neck0;
    *nh = *h;
    nh->nverts = n;
    nh->nidx = ni;
    nh->nparts = np;
    nh->pos_frac = (s8)pf;
    *m = *dm;
    m->h = nh;
    m->verts = v;
    m->idx = idx;
    m->parts = parts;
    if (neck) { nh->nmats = (u16)(h->nmats + 1); m->mats = mats; m->tex = tex; }
    m->gpu = NULL;
    r_model_upload(m, ar);
    a->head = m;
    a->head_tex[0] = a->head_tex[1] = 0;
    a->head_raw = 1;
    if (face) {
        char p[96];
        snprintf(p, sizeof p, "menudata/partdb/%s_dflt.brt", face);
        a->head_tex[0] = texcache_get(p);
        snprintf(p, sizeof p, "menudata/partdb/%s_blink.brt", face);
        a->head_tex[1] = texcache_get(p);
    }
    if (own >= 0) {
        a->b_head = own;
        a->head_hide = 1ull << own;
        for (int b = 0; b < a->skel->nbones && b < 64; b++)
            if (strstr(a->skel->bones[b].name, "hair") || strstr(a->skel->bones[b].name, "hat")) a->head_hide |= 1ull << b;
    }
    return 1;
}

int actor_graft_legs(Actor *a, Arena *ar, const char *root, const char *model_rel) {
    char sp[128];
    snprintf(sp, sizeof sp, "%.*s.brs", (int)strlen(model_rel) - 4, model_rel);
    Model *sm = model_load(ar, root, model_rel);
    Skeleton *ss = sm ? skel_load(ar, root, sp) : NULL;
    const Skeleton *ds = a->skel;
    const Model *dm = a->model;
    if (!ss || !ds) return 0;
    static BonePose pose[MAX_BONES];
    static Mat4 gs[MAX_BONES];
    skel_bind(ss, pose);
    skel_world(ss, pose, gs);
    static Mat4 gd[MAX_BONES];
    memcpy(gd, standing_bones(a), sizeof(Mat4) * (size_t)ds->nbones);
    static Actor tmp; /* the source's standing pose too (its cutscene bind pose is mid-gesture) */
    if (actor_init(&tmp, ar, root, model_rel, "zz_")) memcpy(gs, standing_bones(&tmp), sizeof(Mat4) * (size_t)ss->nbones);
    /* leg bones: source prefix -> this skeleton's prefix (guy1 l_th2207 -> rr1 l_thghbr ...) */
    static const char *pre[][2] = {{"l_th", "l_th"}, {"l_kn", "l_kn"}, {"l_an", "l_an"}, {"l_ba", "l_ba"}, {"l_to", "l_to"}, {"l_leg", "l_leg"},
                                   {"r_th", "r_th"}, {"r_kn", "r_kn"}, {"r_an", "r_an"}, {"r_ba", "r_ba"}, {"r_to", "r_to"}, {"r_leg", "rt_leg"}};
    int bmap[MAX_BONES], side[MAX_BONES];
    u64 dleg = 0;
    for (int b = 0; b < ss->nbones && b < MAX_BONES; b++) {
        bmap[b] = -1;
        for (int k = 0; k < 12; k++)
            if (!strncmp(ss->bones[b].name, pre[k][0], strlen(pre[k][0]))) {
                int d = skel_find_bone(ds, pre[k][1]);
                if (d < 0 && k == 11) d = skel_find_bone(ds, "r_leg");
                if (d >= 0) { bmap[b] = d; side[b] = k / 6; dleg |= 1ull << d; }
            }
    }
    int dth[2] = {skel_find_bone(ds, "l_th"), skel_find_bone(ds, "r_th")}, sth[2] = {skel_find_bone(ss, "l_th"), skel_find_bone(ss, "r_th")};
    if (dth[0] < 0 || dth[1] < 0 || sth[0] < 0 || sth[1] < 0 || !dleg) return 0;
    f32 dps = 1.0f / (f32)(1 << dm->h->pos_frac), sps = 1.0f / (f32)(1 << sm->h->pos_frac);
    f32 sus = 1.0f / (f32)(1 << sm->h->uv_frac);
    /* leg length (hip joint -> sole) of both, for the scale */
    f32 dmin = 1e9f, smin = 1e9f;
    for (u32 k = 0; k < dm->h->nverts; k++)
        if ((dleg >> dm->verts[k].bone) & 1)
            dmin = MIN(dmin, m4_point(&gd[dm->verts[k].bone], v3(dm->verts[k].pos[0] * dps, dm->verts[k].pos[1] * dps, dm->verts[k].pos[2] * dps)).y);
    for (u32 k = 0; k < sm->h->nverts; k++)
        if (sm->verts[k].bone < ss->nbones && bmap[sm->verts[k].bone] >= 0)
            smin = MIN(smin, m4_point(&gs[sm->verts[k].bone], v3(sm->verts[k].pos[0] * sps, sm->verts[k].pos[1] * sps, sm->verts[k].pos[2] * sps)).y);
    f32 sc = (gd[dth[0]].m[13] - dmin) / MAX(0.01f, gs[sth[0]].m[13] - smin);
    if (plat_getenv("BRW_HEADDBG"))
        LOG("graft legs %s: hip y %.2f / %.2f, sole %.2f / %.2f -> scale %.2f", model_rel, gd[dth[0]].m[13], gs[sth[0]].m[13], dmin, smin, sc);
    u32 nv0 = dm->h->nverts, nvs = sm->h->nverts;
    BrmVert *v = (BrmVert *)arena_alloc(ar, sizeof(BrmVert) * (nv0 + nvs), 32);
    u16 *idx = (u16 *)arena_alloc(ar, sizeof(u16) * (dm->h->nidx + sm->h->nidx), 32);
    BrmPart *parts = (BrmPart *)arena_alloc(ar, sizeof(BrmPart) * (dm->h->nparts + sm->h->nparts), 4);
    BrmMat *mats = (BrmMat *)arena_alloc(ar, sizeof(BrmMat) * (dm->h->nmats + sm->h->nmats), 4);
    u32 *tex = (u32 *)arena_alloc(ar, sizeof(u32) * (dm->h->nmats + sm->h->nmats), 4);
    u16 *map = (u16 *)arena_alloc(ar, sizeof(u16) * nvs, 4);
    BrmHeader *nh = (BrmHeader *)arena_alloc(ar, sizeof *nh, 8);
    Model *m = (Model *)arena_alloc(ar, sizeof *m, 8);
    if (!v || !idx || !parts || !mats || !tex || !map || !nh || !m || nv0 + nvs > 65535) return 0;
    memcpy(v, dm->verts, sizeof(BrmVert) * nv0);
    u32 n = nv0;
    for (u32 k = 0; k < nvs; k++) {
        const BrmVert *s = &sm->verts[k];
        map[k] = 0xffff;
        if (s->bone >= ss->nbones || bmap[s->bone] < 0) continue;
        int db = bmap[s->bone], sd = side[s->bone];
        Vec3 w = m4_point(&gs[s->bone], v3(s->pos[0] * sps, s->pos[1] * sps, s->pos[2] * sps));
        Vec3 so = v3(gs[sth[sd]].m[12], gs[sth[sd]].m[13], gs[sth[sd]].m[14]), dO = v3(gd[dth[sd]].m[12], gd[dth[sd]].m[13], gd[dth[sd]].m[14]);
        Vec3 l = m4_inv_point(&gd[db], v3_add(dO, v3_scale(v3_sub(w, so), sc)));
        v[n] = *s;
        v[n].bone = (u16)db;
        v[n].pos[0] = q16(l.x, dm->h->pos_frac); v[n].pos[1] = q16(l.y, dm->h->pos_frac); v[n].pos[2] = q16(l.z, dm->h->pos_frac);
        v[n].uv[0] = q16(s->uv[0] * sus, dm->h->uv_frac); v[n].uv[1] = q16(s->uv[1] * sus, dm->h->uv_frac);
        map[k] = (u16)n++;
    }
    u32 ni = 0;
    u16 np = 0;
    for (u16 p = 0; p < dm->h->nparts; p++) { /* ours without the legs */
        const BrmPart *q = &dm->parts[p];
        u32 first = ni;
        for (u32 t = q->first; t + 2 < q->first + q->count; t += 3) {
            u16 a0 = dm->idx[t], a1 = dm->idx[t + 1], a2 = dm->idx[t + 2];
            if (((dleg >> v[a0].bone) | (dleg >> v[a1].bone) | (dleg >> v[a2].bone)) & 1) continue;
            idx[ni++] = a0; idx[ni++] = a1; idx[ni++] = a2;
        }
        if (ni > first) { parts[np] = *q; parts[np].first = first; parts[np].count = ni - first; np++; }
    }
    for (u16 p = 0; p < sm->h->nparts; p++) { /* + the other's legs */
        const BrmPart *q = &sm->parts[p];
        u32 first = ni;
        for (u32 t = q->first; t + 2 < q->first + q->count; t += 3) {
            u16 a0 = map[sm->idx[t]], a1 = map[sm->idx[t + 1]], a2 = map[sm->idx[t + 2]];
            if (a0 == 0xffff || a1 == 0xffff || a2 == 0xffff) continue;
            idx[ni++] = a0; idx[ni++] = a1; idx[ni++] = a2;
        }
        if (ni > first) { parts[np] = *q; parts[np].mat = (u16)(q->mat + dm->h->nmats); parts[np].first = first; parts[np].count = ni - first; np++; }
    }
    memcpy(mats, dm->mats, sizeof(BrmMat) * dm->h->nmats);
    memcpy(mats + dm->h->nmats, sm->mats, sizeof(BrmMat) * sm->h->nmats);
    memcpy(tex, dm->tex, sizeof(u32) * dm->h->nmats);
    memcpy(tex + dm->h->nmats, sm->tex, sizeof(u32) * sm->h->nmats);
    *nh = *dm->h;
    nh->nverts = n;
    nh->nidx = ni;
    nh->nparts = np;
    nh->nmats = (u16)(dm->h->nmats + sm->h->nmats);
    *m = *dm;
    m->h = nh;
    m->verts = v;
    m->idx = idx;
    m->parts = parts;
    m->mats = mats;
    m->tex = tex;
    m->gpu = NULL;
    r_model_upload(m, ar);
    a->model = m;
    a->own_tex = 1;
    a->feet_fixed = 0;
    return 1;
}

int actor_retexture(Actor *a, Arena *ar, const char *match, const char *rel) {
    return actor_retexture_tex(a, ar, match, texcache_get(rel));
}

int actor_retexture_tex(Actor *a, Arena *ar, const char *match, u32 t) {
    if (!t) return 0;
    const Model *b = a->model;
    if (!a->own_tex) { /* own model header + texture list, geometry shared */
        Model *m = (Model *)arena_alloc(ar, sizeof *m, 8);
        u32 *tex = (u32 *)arena_alloc(ar, sizeof(u32) * b->h->nmats, 4);
        if (!m || !tex) return 0;
        *m = *b;
        memcpy(tex, b->tex, sizeof(u32) * b->h->nmats);
        m->tex = tex;
        a->model = m;
        a->own_tex = 1;
    }
    int n = 0;
    for (int i = 0; i < a->model->h->nmats; i++)
        if (strstr(a->model->mats[i].tex, match)) {
            a->model->tex[i] = t;
            n++;
        }
    return n;
}

static int whiten_verts(Model *m, Arena *ar) {
    BrmVert *v = (BrmVert *)arena_alloc(ar, sizeof(BrmVert) * m->h->nverts, 32);
    if (!v) return 0;
    memcpy(v, m->verts, sizeof(BrmVert) * m->h->nverts);
    for (u32 i = 0; i < m->h->nverts; i++) {
        u32 l = MAX(v[i].rgba[0], MAX(v[i].rgba[1], v[i].rgba[2]));
        u8 c = (u8)MIN(255u, 175 + l * 80 / 255);
        v[i].rgba[0] = v[i].rgba[1] = v[i].rgba[2] = c;
    }
    m->verts = v;
    m->gpu = NULL;
    r_model_upload(m, ar);
    return 1;
}

/* rr1's torso: the sides, the back and the top all sample one texel of the chest texture (1.2,15.2 of 32) - here they get the
 * chest's own rows by their height (column u), so a print's horizontal line goes on all the way round */
int actor_print_all(Actor *a, Arena *ar, int parts) {
    static BonePose pose[MAX_BONES];
    static Mat4 bw[MAX_BONES];
    actor_retexture_tex(a, ar, "\x01", 1); /* (our own copy of a->model) */
    if (!a->own_tex || !a->skel) return 0;
    Model *m = (Model *)a->model;
    const BrmHeader *h = m->h;
    BrmVert *v = (BrmVert *)arena_alloc(ar, sizeof(BrmVert) * h->nverts, 32);
    if (!v) return 0;
    memcpy(v, m->verts, sizeof(BrmVert) * h->nverts);
    skel_sample(a->skel, 0, 0.0f, pose);
    for (int i = 0; i < a->skel->nbones; i++) pose[i].rot = (Quat){0, 0, 0, 1};
    skel_world(a->skel, pose, bw);
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), us = 32.0f / (f32)(1 << h->uv_frac);
    int n = 0;
    for (u16 p = 0; p < h->nparts; p++) {
        const char *tex = m->mats[m->parts[p].mat].tex;
        int chest = strstr(tex, "_chst") != NULL;
        if (!(chest ? parts & 1 : strstr(tex, "rr_leg") || strstr(tex, "leg_peg") ? parts & 2 : 0)) continue;
        for (u32 t = m->parts[p].first; t < m->parts[p].first + m->parts[p].count; t++) {
            const BrmVert *q = &m->verts[m->idx[t]];
            f32 tu = q->uv[0] * us, tv = q->uv[1] * us;
            if (q->bone >= a->skel->nbones || (chest && tu < 2.0f && tv >= 17.5f && tv < 27.5f)) continue; /* (the hands stay) */
            if (chest && tu > 2.0f) continue; /* (the front has its picture) */
            Vec3 w = m4_point(&bw[q->bone], v3(q->pos[0] * ps, q->pos[1] * ps, q->pos[2] * ps));
            f32 k[2] = {(w.x + w.z * 0.8f) * 9.0f + 40.0f, w.y * 9.0f + 40.0f};
            for (int c = 0; c < 2; c++) { /* to and fro over 4 .. 30 of the picture */
                f32 f = fmodf(fabsf(k[c]), 52.0f);
                v[m->idx[t]].uv[c] = (s16)((4.0f + (f > 26.0f ? 52.0f - f : f)) / us);
            }
            n++;
        }
    }
    m->verts = v;
    m->gpu = NULL;
    r_model_upload(m, ar);
    return n;
}
int actor_torso_wrap(Actor *a, Arena *ar, f32 u) {
    static BonePose pose[MAX_BONES];
    static Mat4 bw[MAX_BONES];
    actor_retexture_tex(a, ar, "\x01", 1); /* (makes sure a->model is our own copy; the match never hits) */
    if (!a->own_tex || !a->skel) return 0;
    Model *m = (Model *)a->model;
    const BrmHeader *h = m->h;
    BrmVert *v = (BrmVert *)arena_alloc(ar, sizeof(BrmVert) * h->nverts, 32);
    if (!v) return 0;
    memcpy(v, m->verts, sizeof(BrmVert) * h->nverts);
    skel_sample(a->skel, 0, 0.0f, pose);
    for (int i = 0; i < a->skel->nbones; i++) pose[i].rot = (Quat){0, 0, 0, 1}; /* (upright: no lean from the walk) */
    skel_world(a->skel, pose, bw);
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), us = 32.0f / (f32)(1 << h->uv_frac), lo = 0, hi = 0;
    int nlo = 0, nhi = 0, n = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (u16 p = 0; p < h->nparts; p++) {
            if (!strstr(m->mats[m->parts[p].mat].tex, "rr_chst")) continue;
            for (u32 t = m->parts[p].first; t < m->parts[p].first + m->parts[p].count; t++) {
                const BrmVert *q = &m->verts[m->idx[t]];
                if (q->bone >= a->skel->nbones) continue;
                f32 tu = q->uv[0] * us, tv = q->uv[1] * us;
                f32 y = m4_point(&bw[q->bone], v3(q->pos[0] * ps, q->pos[1] * ps, q->pos[2] * ps)).y;
                if (pass == 0) { /* the front's own rows: 0 at the waist, 32 at the neck */
                    if (tu > 2.0f && tv < 0.5f) lo += y, nlo++;
                    if (tu > 2.0f && tv > 31.5f) hi += y, nhi++;
                } else if (fabsf(tu - 1.2f) < 0.15f && fabsf(tv - 15.2f) < 0.3f) {
                    f32 k = CLAMP((y - lo) / (hi - lo), 0.0f, 1.0f) * 31.0f + 0.5f;
                    v[m->idx[t]].uv[0] = (s16)(u / us), v[m->idx[t]].uv[1] = (s16)(k / us);
                    n++;
                }
            }
        }
        if (pass == 0) {
            if (!nlo || !nhi) return 0;
            lo /= (f32)nlo, hi /= (f32)nhi;
            if (hi - lo < 0.1f) return 0;
        }
    }
    m->verts = v;
    m->gpu = NULL;
    r_model_upload(m, ar);
    return n;
}

void actor_whiten(Actor *a, Arena *ar) {
    actor_retexture_tex(a, ar, "", 1); /* (makes sure a->model is our own copy; the match never hits) */
    if (!a->own_tex) return;
    whiten_verts((Model *)a->model, ar);
    if (a->head) { /* our own copy of the minifig head too: its back is baked in shadow (grey on a white skull) */
        Model *h = (Model *)arena_alloc(ar, sizeof *h, 8);
        if (!h) return;
        *h = *a->head;
        if (whiten_verts(h, ar)) a->head = h;
    }
}

void actor_make_metal(Actor *a, Arena *ar) {
    const Model *b = a->model;
    Model *m = (Model *)arena_alloc(ar, sizeof *m, 8);
    BrmVert *v = (BrmVert *)arena_alloc(ar, sizeof(BrmVert) * b->h->nverts, 32);
    BrmMat *mats = (BrmMat *)arena_alloc(ar, sizeof(BrmMat) * b->h->nmats, 4);
    u32 *tex = (u32 *)arena_alloc(ar, sizeof(u32) * b->h->nmats, 4);
    if (!m || !v || !mats || !tex) return;
    *m = *b;
    memcpy(v, b->verts, sizeof(BrmVert) * b->h->nverts);
    for (u32 i = 0; i < b->h->nverts; i++) { /* polished steel: bright, a little blue, shading kept */
        u32 l = (v[i].rgba[0] + v[i].rgba[1] + v[i].rgba[2]) / 3;
        u32 c = 120 + l / 2 + ((i * 2654435761u) >> 29) * 6;
        v[i].rgba[0] = (u8)MIN(255u, c);
        v[i].rgba[1] = (u8)MIN(255u, c + 6);
        v[i].rgba[2] = (u8)MIN(255u, c + 18);
    }
    memcpy(mats, b->mats, sizeof(BrmMat) * b->h->nmats);
    for (int i = 0; i < b->h->nmats; i++) mats[i].flags &= ~MAT_TEXTURED;
    memset(tex, 0, sizeof(u32) * b->h->nmats);
    m->verts = v;
    m->mats = mats;
    m->tex = tex;
    m->gpu = NULL;
    r_model_upload(m, ar);
    a->metal = m;
}

int actor_graft_driver(Actor *a, Arena *ar, const char *root, const char *prefix) {
    char mp[96], sp[96];
    snprintf(mp, sizeof mp, "gamedata/common/%spelvis.brm", prefix);
    snprintf(sp, sizeof sp, "gamedata/common/%spelvis.brs", prefix);
    Model *m = model_load(ar, root, mp);
    Skeleton *s = m ? skel_load(ar, root, sp) : NULL;
    Mat4 *bones = s ? (Mat4 *)arena_alloc(ar, sizeof(Mat4) * s->nbones, 16) : NULL;
    if (!bones) return 0;
    static BonePose pose[MAX_BONES];
    skel_sample(s, skel_find_clip(s, "default"), 0.0f, pose);
    skel_world(s, pose, bones);
    a->upper = m;
    a->upper_bones = bones;
    a->upper_nb = s->nbones;
    a->upper_root = v3(bones[0].m[12], bones[0].m[13], bones[0].m[14]);
    a->upper_arm[0] = skel_find_bone(s, "arm_l");
    a->upper_arm[1] = skel_find_bone(s, "arm_r");
    for (int c = 0; c < 4; c++) { /* model space: x * 0.3 (no lap forward), y squashed onto the top of the hips (0.7) */
        bones[0].m[c * 4 + 0] *= 0.3f;
        bones[0].m[c * 4 + 1] *= 0.08f;
    }
    bones[0].m[13] += 0.7f * 0.92f;
    a->upper_neck = NULL;
    { /* 19-12 (figure IDs 11 / 17 / 19): the black knight's, the pharaoh's and the king's heads sat down in the torso - lifted,
       * with a yellow neck from inside the torso up into the head (as the racer heads' necks, put_head) */
        static const struct { const char *pre; f32 lift; } k_lift[] = {{"bk", 0.275f}, {"pm", 0.275f}, {"rk", 0.245f}}; /* (19-12: 0.45 / 0.45 / 0.40, then 0.30 / 0.30 / 0.27 - the necks too long; ID 78's is short) */
        int hb = skel_find_bone(s, "head");
        for (int i = 0; i < (int)(sizeof k_lift / sizeof *k_lift) && hb >= 0; i++) {
            if (strcmp(prefix, k_lift[i].pre)) continue;
            f32 L = plat_getenv("BRW_HEADLIFT") ? (f32)atof(plat_getenv("BRW_HEADLIFT")) : k_lift[i].lift;
            for (int b = 0; b < s->nbones; b++) {
                int under = 0;
                for (int q = b; q >= 0 && q < s->nbones; q = s->bones[q].parent) if (q == hb) { under = 1; break; }
                if (under) bones[b].m[13] += L;
            }
            MeshBuilder mb;
            if (!mb_begin(&mb, ar, 4.0f)) break;
            enum { N = 10 };
            const f32 r = 0.45f, y0 = 2.3f, y1 = 2.5f + L + 0.15f;
            f32 uv[8] = {0};
            for (int k = 0; k < N; k++) {
                f32 a0 = 6.2831853f * k / N, a1 = 6.2831853f * (k + 1) / N;
                u32 c[4];
                for (int e = 0; e < 4; e++) {
                    f32 an = (e == 1 || e == 2) ? a1 : a0, sh = 150.0f + 70.0f * (0.5f + 0.5f * cosf(an)); /* (light from +x, the face side) */
                    c[e] = (u32)(sh * 0xF2 / 255) << 16 | (u32)(sh * 0xCD / 255) << 8 | (u32)(sh * 0x37 / 255);
                }
                Vec3 q[4] = {v3(cosf(a0) * r, y0, sinf(a0) * r), v3(cosf(a1) * r, y0, sinf(a1) * r), v3(cosf(a1) * r, y1, sinf(a1) * r), v3(cosf(a0) * r, y1, sinf(a0) * r)};
                mb_quad4(&mb, q, uv, c);
                Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                u32 c2[4] = {c[0], c[3], c[2], c[1]};
                mb_quad4(&mb, q2, uv, c2);
            }
            a->upper_neck = mb_finish(&mb, "driver neck");
        }
    }
    if (plat_getenv("BRW_LEGDBG")) { /* debug: where the driver's vertices are, per bone (seated legs?) */
        f32 ps = 1.0f / (f32)(1 << m->h->pos_frac);
        for (int b = 0; b < s->nbones; b++) {
            Vec3 mn = v3(1e9f, 1e9f, 1e9f), mx = v3(-1e9f, -1e9f, -1e9f);
            int n = 0;
            for (u32 i = 0; i < m->h->nverts; i++) {
                if (m->verts[i].bone != b) continue;
                Vec3 p = m4_point(&bones[b], v3(m->verts[i].pos[0] * ps, m->verts[i].pos[1] * ps, m->verts[i].pos[2] * ps));
                mn = v3(MIN(mn.x, p.x), MIN(mn.y, p.y), MIN(mn.z, p.z));
                mx = v3(MAX(mx.x, p.x), MAX(mx.y, p.y), MAX(mx.z, p.z));
                n++;
            }
            if (n) LOG("graft %s bone %d %s: %d verts x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f (root y %.1f)", prefix, b, s->bones[b].name, n,
                       mn.x, mx.x, mn.y, mx.y, mn.z, mx.z, a->upper_root.y);
        }
    }
    /* the legs of the walking figure stay, everything from the waist up is replaced */
    static const char *legs[] = {"l_th", "r_th", "l_kn", "r_kn", "l_an", "r_an", "l_ba", "r_ba", "l_to", "r_to", "l_leg", "rt_leg", "r_leg"};
    a->keep_mask = 0;
    for (int b = 0; b < a->skel->nbones && b < 64; b++) {
        int keep = b == a->b_root;
        for (int k = 0; k < (int)(sizeof legs / sizeof legs[0]) && !keep; k++)
            keep = !strncmp(a->skel->bones[b].name, legs[k], strlen(legs[k]));
        if (keep) a->keep_mask |= 1ull << b;
    }
    return 1;
}

Mat4 actor_matrix(const Actor *a) {
    Vec3 f = v3(cosf(a->yaw), 0, -sinf(a->yaw)), up = v3(0, 1, 0), s = v3_cross(f, up);
    Mat4 m = {{f.x, f.y, f.z, 0, up.x, up.y, up.z, 0, s.x, s.y, s.z, 0, a->pos.x, a->pos.y, a->pos.z, 1}};
    return m;
}

#define GYM_ARM_OUT 0.55f /* (18-12: big arms move out from the chest this much) */
#define FAT_ARM_OUT 0.92f /* (16-12: 1.6 - out over the belly; 17-12: then they floated in the air beside him - now at the shoulders' own edge) */
static Vec3 fat_hand(const Actor *a, int s, int b, f32 sw, f32 sc) { /* (16-12: a fat figure's arms sit out by the belly) */
    Vec3 p = v3(a->bones[b].m[12], a->bones[b].m[13], a->bones[b].m[14]);
    int sh = a->b_shoulder[s];
    if (a->fat_body > 0 && sh >= 0) p.x += a->bones[sh].m[12] * (a->fat_body - 1.0f), p.z += a->bones[sh].m[14] * (a->fat_body - 1.0f) * FAT_ARM_OUT;
    if (a->arm_k > 1.0f && sh >= 0) p.z += a->bones[sh].m[14] * (a->arm_k - 1.0f) * GYM_ARM_OUT;
    return v3(p.x * sw, p.y * sc, p.z * sw);
}
Vec3 actor_hand_s(const Actor *a, int s) { /* (s 0 = the left hand, 1 = the right) */
    Mat4 m = actor_matrix(a);
    int b = a->b_wrist[s] >= 0 ? a->b_wrist[s] : a->b_elbow[s];
    if (b < 0) return v3_add(a->pos, v3(0, 2.5f, 0));
    f32 sc = a->draw_scale > 0 ? a->draw_scale : 1.0f, sw = sc * (a->draw_wide > 0 ? a->draw_wide : 1.0f);
    Vec3 p = fat_hand(a, s, b, sw, sc);
    return m4_point(&m, p);
}
Vec3 actor_hand(const Actor *a) {
    Mat4 m = actor_matrix(a);
    int b = a->b_wrist[1] >= 0 ? a->b_wrist[1] : a->b_elbow[1];
    if (b < 0) return v3_add(a->pos, v3(0, 2.5f, 0));
    f32 sc = a->draw_scale > 0 ? a->draw_scale : 1.0f, sw = sc * (a->draw_wide > 0 ? a->draw_wide : 1.0f); /* (giants, big figs) */
    Vec3 p = fat_hand(a, 1, b, sw, sc);
    return m4_point(&m, p);
}

Vec3 actor_face_at(const Actor *a) { /* the middle of the head the face is on */
    Vec3 c = v3(0, 3.6f, 0);
    if (a->face_mat >= 0) {
        f32 k = 1.0f / (f32)(1 << a->model->h->pos_frac), n = 0;
        Vec3 s = v3(0, 0, 0);
        for (int q = 0; q < a->model->h->nparts; q++) {
            if (a->model->parts[q].mat != a->face_mat) continue;
            for (u32 i = 0; i < a->model->parts[q].count; i++) {
                const BrmVert *v = &a->model->verts[a->model->idx[a->model->parts[q].first + i]];
                s = v3_add(s, m4_point(&a->bones[v->bone & 63], v3(v->pos[0] * k, v->pos[1] * k, v->pos[2] * k))), n += 1.0f;
            }
        }
        if (n > 0) c = v3_scale(s, 1.0f / n);
    }
    Mat4 m = actor_matrix(a);
    return m4_point(&m, c);
}

/* roll: tumble around the walking direction (pi/2 = lying on its side); lift: raise the pivot */
void actor_draw_tilted(Actor *a, f32 roll, f32 lift) {
    Vec3 f = v3(cosf(a->yaw), 0, -sinf(a->yaw)), up0 = v3(0, 1, 0);
    if (a->swim > 0.01f) { /* on the belly: the body leans forward till it lies flat, head first */
        f32 p = a->swim * 1.45f;
        Vec3 f2 = v3_sub(v3_scale(f, cosf(p)), v3_scale(up0, sinf(p)));
        up0 = v3_add(v3_scale(up0, cosf(p)), v3_scale(f, sinf(p)));
        f = f2;
        lift -= a->swim * 0.35f;
    } else if (a->flop > 0.001f) { /* stiff as a board, over the toes */
        f32 p = a->flop * 1.5f;
        Vec3 f2 = v3_sub(v3_scale(f, cosf(p)), v3_scale(up0, sinf(p)));
        up0 = v3_add(v3_scale(up0, cosf(p)), v3_scale(f, sinf(p)));
        f = f2;
        lift += a->flop * 0.75f;
    } else if (a->sit == 3 && roll == 0) { /* on the back: head away from the way he faces */
        Vec3 f2 = up0;
        up0 = v3_scale(f, -1.0f), f = f2;
        lift += 0.55f;
    }
    Vec3 up = v3_add(v3_scale(up0, cosf(roll)), v3_scale(v3_cross(f, up0), sinf(roll)));
    Vec3 s = v3_cross(f, up);
    f32 sc = a->draw_scale > 0 ? a->draw_scale : 1.0f, sw = sc * (a->draw_wide > 0 ? a->draw_wide : 1.0f);
    Mat4 m = {{f.x * sw, f.y * sw, f.z * sw, 0, up.x * sc, up.y * sc, up.z * sc, 0, s.x * sw, s.y * sw, s.z * sw, 0,
               a->pos.x, a->pos.y + lift + 0.3f, a->pos.z, 1}};  /* +0.3: the feet on (not in) the ground */
    if (g_actor_mirror) m = m4_mul(g_actor_mirror, &m);
    const Mat4 *bones = a->bones;
    static Mat4 stretched[MAX_BONES];
    if (a->leg_stretch > 1.0f) { /* long legs: leg bones scaled up from the ground, the body lifted onto them */
        f32 k = a->leg_stretch, lift_up = (k - 1.0f) * a->hip_height;
        for (int b = 0; b < a->skel->nbones; b++) {
            stretched[b] = a->bones[b];
            if (b < 64 && (a->leg_mask >> b) & 1) {
                for (int c = 0; c < 4; c++) stretched[b].m[c * 4 + 1] *= k;
            } else {
                stretched[b].m[13] += lift_up;
            }
        }
        bones = stretched;
    }
    if (a->fat_body > 0 || a->fat_legs > 0 || a->fat_head > 0 || a->arm_k > 1.0f || a->leg_k > 1.0f) { /* 16-12: fat from the burgers (model space: x forward, z sideways);
                                                                                                        * 18-12: big arms / legs from the gym */
        static Mat4 fat[MAX_BONES];
        f32 kb = a->fat_body > 0 ? a->fat_body : 1.0f, kl = a->fat_legs > 0 ? a->fat_legs : 1.0f, kh = a->fat_head > 0 ? a->fat_head : 1.0f;
        f32 ka = a->arm_k > 1.0f ? a->arm_k : 1.0f, kg = a->leg_k > 1.0f ? a->leg_k : 1.0f;
        int nb = MIN(a->skel->nbones, MAX_BONES), neck = a->b_upright[2];
        for (int b = 0; b < nb; b++) {
            Mat4 *o = &fat[b];
            *o = bones[b];
            int arm = -1, head = 0; /* (which part: up the parents to a shoulder / past the neck) */
            for (int q = b; q >= 0 && q < nb; q = a->skel->bones[q].parent) {
                if (q == a->b_shoulder[0] || q == a->b_shoulder[1]) { arm = q; break; }
                if (neck >= 0 && q != b && a->skel->bones[q].parent >= 0 && q == neck) { head = 1; break; }
                if (q == neck) break;
            }
            if (arm >= 0) { /* an arm: not thicker - out to the side of the wider belly (and forward with it) */
                o->m[12] += bones[arm].m[12] * (kb - 1.0f);
                o->m[14] += bones[arm].m[14] * (kb - 1.0f) * FAT_ARM_OUT;
                if (ka > 1.0f) { /* (gym: thicker round its own bone - forward and sideways - and out from the chest) */
                    for (int c = 0; c < 3; c++) o->m[c * 4] *= ka, o->m[c * 4 + 2] *= ka;
                    o->m[14] += bones[arm].m[14] * (ka - 1.0f) * GYM_ARM_OUT;
                }
            } else if (head) { /* the head (+ hat): wider and deeper round its own bone */
                for (int c = 0; c < 3; c++) o->m[c * 4] *= kh, o->m[c * 4 + 2] *= kh;
            } else { /* the belly / the legs: wider and deeper from the middle (the legs spread a little) */
                int leg = b < 64 && ((a->leg_mask >> b) & 1);
                f32 k = leg ? kl : kb;
                for (int c = 0; c < 4; c++) o->m[c * 4] *= k, o->m[c * 4 + 2] *= k;
                if (leg && kg > 1.0f) { /* (gym: thicker round its own bone, set a little apart) */
                    for (int c = 0; c < 3; c++) o->m[c * 4] *= kg, o->m[c * 4 + 2] *= kg;
                    o->m[14] += bones[b].m[14] * (kg - 1.0f) * 0.5f;
                }
            }
        }
        bones = fat;
    }
    { static int dbg = -1; if (dbg < 0) dbg = plat_getenv("BRW_HEADDBG") != NULL; /* test: where rr1's helmet / face sit (pose space) */
      if (dbg == 1 && a->b_hide >= 0 && bones[18].m[15] != 0 && a->skel->nbones > 20) {
          dbg = 2;
          f32 ps = 1.0f / (f32)(1 << a->model->h->pos_frac);
          for (int bb = 17; bb <= 20; bb++) {
              Vec3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
              for (u32 v = 0; v < a->model->h->nverts; v++) {
                  const BrmVert *wv = &a->model->verts[v];
                  if (wv->bone != bb) continue;
                  Vec3 q = m4_point(&bones[bb], v3(wv->pos[0] * ps, wv->pos[1] * ps, wv->pos[2] * ps));
                  lo = v3(MIN(lo.x, q.x), MIN(lo.y, q.y), MIN(lo.z, q.z)); hi = v3(MAX(hi.x, q.x), MAX(hi.y, q.y), MAX(hi.z, q.z));
              }
              const Mat4 *M = &bones[bb];
              LOG("headdbg bone %d %s: %.2f..%.2f %.2f..%.2f %.2f..%.2f  origin %.2f %.2f %.2f  x(%.2f %.2f %.2f) y(%.2f %.2f %.2f)", bb, a->skel->bones[bb].name,
                  lo.x, hi.x, lo.y, hi.y, lo.z, hi.z, M->m[12], M->m[13], M->m[14], M->m[0], M->m[1], M->m[2], M->m[4], M->m[5], M->m[6]);
          }
      } }
    static Mat4 hidden[MAX_BONES];
    Mat4 head_bone = m4_identity();
    int draw_head = a->head && a->b_head >= 0 && a->b_head < a->skel->nbones && !a->upper;
    if (draw_head) head_bone = bones[a->b_head];
    if (a->b_hide >= 0 && a->b_hide < a->skel->nbones && !a->upper) { /* the spare head: shrunk to a point (inside the neck) */
        memcpy(hidden, bones, sizeof(Mat4) * (size_t)a->skel->nbones);
        Mat4 *h = &hidden[a->b_hide];
        for (int c = 0; c < 12; c++) h->m[c] = 0;
        if (draw_head) { /* our head instead: the racing helmet and its little face go too */
            f32 hk = a->helmet_over * (a->head_s > 0 ? a->head_s : 1.0f); /* (0: the helmet goes; else it is kept, scaled round its bone, over the head) */
            for (int c = 0; c < 12; c++) hidden[a->b_head].m[c] *= hk;
            if (a->b_helmet_face >= 0) for (int c = 0; c < 12; c++) hidden[a->b_helmet_face].m[c] = 0;
        }
        bones = hidden;
    } else if (draw_head && a->head_hide) { /* another figure: its own head and hair shrunk away under the driver's head */
        memcpy(hidden, bones, sizeof(Mat4) * (size_t)a->skel->nbones);
        for (int b = 0; b < a->skel->nbones && b < 64; b++)
            if ((a->head_hide >> b) & 1) for (int c = 0; c < 12; c++) hidden[b].m[c] = 0;
        bones = hidden;
    }
    u32 tint_on = a->tint ? a->tint : a->paint;
    if (tint_on) r_skin_tint(tint_on);
    if (a->alpha) r_skin_alpha(a->alpha);
    Model *draw_model = (a->metal_on && a->metal) ? a->metal : a->model;
    u32 saved = 0;
    if (a->face_mat >= 0) { /* swap the face texture for the current expression */
        saved = a->model->tex[a->face_mat];
        int e = a->blink_timer < 0 ? EXPR_BLINK : a->expr;
        if (a->face_tex[e]) a->model->tex[a->face_mat] = a->face_tex[e];
    }
    unsigned long long blush = 0; /* the head's bones, when it is not our own head */
    if (a->hot && !tint_on && !draw_head && a->face_mat >= 0)
        for (int q = 0; q < a->model->h->nparts; q++)
            if (a->model->parts[q].mat == a->face_mat && a->model->parts[q].count) blush |= 1ull << (a->model->verts[a->model->idx[a->model->parts[q].first]].bone & 63);
    if (a->upper) { /* legs of this figure + a driver's upper body on the hips */
        static Mat4 tmp[MAX_BONES];
        Vec3 hip = v3(a->bones[a->b_root].m[12], a->bones[a->b_root].m[13], a->bones[a->b_root].m[14]);
        for (int b = 0; b < a->skel->nbones; b++) {
            if (b < 64 && (a->keep_mask >> b) & 1) {
                tmp[b] = a->bones[b];
            } else { /* collapse to a point inside the hips */
                memset(&tmp[b], 0, sizeof tmp[b]);
                tmp[b].m[12] = hip.x; tmp[b].m[13] = hip.y; tmp[b].m[14] = hip.z; tmp[b].m[15] = 1;
            }
        }
        r_draw_skinned(a->model, &m, tmp, a->skel->nbones);
        Mat4 off = m4_translate(v3_sub(v3(hip.x, hip.y - 0.55f, hip.z), a->upper_root)), um = m4_mul(&m, &off);
        /* the driver's arms held a steering wheel (pointing forward): turned down round the shoulder and swung like the legs,
         * the right one raised for aiming / punching, both up for cheering - in the same stop-motion steps */
        static Mat4 ub[MAX_BONES];
        int nb = MIN(a->upper_nb, MAX_BONES);
        memcpy(ub, a->upper_bones, sizeof(Mat4) * (size_t)nb);
        f32 am = MIN(a->held_amt, 1.15f), ph = a->held_phase;
        for (int s = 0; s < 2; s++) {
            int b = a->upper_arm[s];
            if (b < 0 || b >= nb) continue;
            f32 th = -1.15f + (s ? -1.0f : 1.0f) * sinf(ph) * 0.75f * am; /* hanging, swinging */
            if (a->swim > 0.01f || a->sit) th = -1.15f;
            if (s == 1 && (a->held_aim > 0.01f || a->held_punch > 0.01f)) th = -1.15f + 1.2f * MAX(a->held_aim, a->held_punch);
            if (a->held_cheer > 0.01f) th = -1.15f + a->held_cheer * 2.9f;
            if (s == 1 && a->held_wave > 0.01f) th = 1.4f + 0.4f * sinf(a->held_time * 11.0f);
            if (!a->on_ground && !a->swim) th = 1.6f;
            Vec3 o = v3(ub[b].m[12], ub[b].m[13], ub[b].m[14]); /* round the shoulder (the bone's origin), about the side axis */
            f32 c = cosf(th), sn = sinf(th);
            Mat4 r = {{c, sn, 0, 0, -sn, c, 0, 0, 0, 0, 1, 0, o.x - (c * o.x - sn * o.y), o.y - (sn * o.x + c * o.y), 0, 1}};
            ub[b] = m4_mul(&r, &ub[b]);
        }
        r_draw_skinned(a->upper, &um, ub, a->upper_nb);
        if (a->upper_neck) r_draw_model(a->upper_neck, &um);
    } else {
        /* see-through (a soldier between the camera and Redbeard: no depth writes): the head first, then the body - the hair /
         * helmet kept over the head (helmet_over) is part of the body and must come last, or the head painted over it */
        int want_head = a->alpha ? 0 : 1;
        for (int pass = 0; pass < 2; pass++) {
            if (pass == (a->alpha ? 1 : 0)) {
                if (a->leg_tint && !tint_on && a->leg_mask) { /* 16-12: the legs in their own colour - the body without them, then them alone */
                    static Mat4 part[MAX_BONES];
                    for (int lg = 0; lg < 2; lg++) {
                        for (int b = 0; b < a->skel->nbones; b++) {
                            part[b] = bones[b];
                            if ((b < 64 && ((a->leg_mask >> b) & 1)) != lg) for (int c = 0; c < 12; c++) part[b].m[c] = 0;
                        }
                        if (lg) r_skin_tint(a->leg_tint);
                        r_draw_skinned(draw_model, &m, part, a->skel->nbones);
                        if (lg) r_skin_tint(0);
                    }
                } else {
                    if (blush) r_skin_blush(blush);
                    r_draw_skinned(draw_model, &m, bones, a->skel->nbones);
                    r_skin_blush(0);
                }
            }
        if (draw_head && pass == want_head) { /* the minifig head on the helmet bone: 1.5 x (the face 0.2 .. 1.0 up the bone, looking along +x) */
            f32 hs = (a->head_raw ? 1.0f : 1.5f) * (a->head_s > 0 ? a->head_s : 1.0f);
            Mat4 sc = {{hs, 0, 0, 0, 0, hs, 0, 0, 0, 0, hs, 0, 0, 0, 0, 1}};
            if (!a->head_raw) sc.m[13] = HEAD_UP * hs; /* (the neck shows: head_raw has it in its vertices) */
            Mat4 hb = m4_mul(&head_bone, &sc), hm = m4_mul(&m, &hb);
            u32 keep = a->head->tex[0], ft = a->head_tex[a->blink_timer < 0 && a->head_tex[1] ? 1 : 0];
            if (ft) a->head->tex[0] = ft;
            if (a->metal_on && a->metal) a->head->tex[0] = 0; /* (silver: no face) */
            static Mat4 one = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
            Mat4 hdm = hm;
            if (a->head_capsp && a->cap_xf_ok && a->head_raw) hdm = m4_mul(&hm, &a->cap_xf); /* (24-12: as the cap below) */
            if (a->hot && !tint_on) r_skin_blush(1);
            r_draw_skinned(a->head, &hdm, &one, 1); /* (not r_draw_model: on PC its display list has the texture baked in -
                                                    * every head showed the same face) */
            r_skin_blush(0);
            a->head->tex[0] = keep;
            if (a->cap && !a->alpha) { /* round 69: the cap (hidden while see-through, like the weapons) */
                Mat4 cm = hm;
                if (a->cap_xf_ok && a->head_raw) cm = m4_mul(&hm, &a->cap_xf);
                if (tint_on) r_draw_skinned(a->cap, &cm, &one, 1); /* (20-12: painted / slimed - the hat too, in the colour) */
                else r_draw_model(a->cap, &cm);
            }
            if (a->visor) { /* round 58: the see-through visor in front of the face (after the head: you see the face through it) */
                r_depth_write(0);
                r_draw_model(a->visor, &hm);
                r_depth_write(1);
            }
        }
        }
        if (a->armor && !a->alpha && a->armor_bone >= 0 && a->armor_bone < a->skel->nbones) { /* 16-12: the armour on the chest */
            Mat4 am = m4_mul(&m, &bones[a->armor_bone]);
            r_draw_model(a->armor, &am);
        }
    }
    if (a->face_mat >= 0) a->model->tex[a->face_mat] = saved;
    if (tint_on) r_skin_tint(0);
    if (a->alpha) r_skin_alpha(255);
}

/* round 69: the minifig cap (LEGO 4485 style) in head space (radius 0.44, top edge 0.80, stud to 1.0; face along +x): a dome from
 * y 0.61 up to 1.11 (clears the stud), a flat peak with a rounded front sticking out ~0.4 forward, a little button on top */
/* 16-12: a radio host's headset in the head's space (like the cap: our head is 1.0 high incl. the knob, radius 0.44, front +x):
 * a band over the top, two ear cups and a little microphone on a boom from the left cup to the mouth */
Model *actor_headset_model(Arena *ar) {
    static Model *m;
    if (m) return m;
    MeshBuilder mb;
    if (!mb_begin(&mb, ar, 1.5f)) return NULL;
    const f32 R = 0.53f, C = 0.42f; /* (the band's radius round the head's middle at y C) */
    for (int i = 0; i < 10; i++) { /* the band: an arc from ear to ear, across the top */
        f32 a0 = 3.1415927f * i / 10, a1 = 3.1415927f * (i + 1) / 10;
        Vec3 p0 = v3(0, C + sinf(a0) * R, cosf(a0) * R), p1 = v3(0, C + sinf(a1) * R, cosf(a1) * R);
        mb_quad(&mb, v3(-0.08f, p0.y, p0.z), v3(0.08f, p0.y, p0.z), v3(0.08f, p1.y, p1.z), v3(-0.08f, p1.y, p1.z), 0x2a2a30, 1.0f);
        mb_quad(&mb, v3(-0.08f, p1.y, p1.z), v3(0.08f, p1.y, p1.z), v3(0.08f, p0.y, p0.z), v3(-0.08f, p0.y, p0.z), 0x2a2a30, 0.8f);
    }
    for (int sd = -1; sd <= 1; sd += 2) { /* the cups */
        mb_box(&mb, v3(-0.2f, C - 0.22f, sd < 0 ? -0.62f : 0.44f), v3(0.2f, C + 0.22f, sd < 0 ? -0.44f : 0.62f), 0x1c1c22);
        mb_box(&mb, v3(-0.14f, C - 0.15f, sd < 0 ? -0.66f : 0.6f), v3(0.14f, C + 0.15f, sd < 0 ? -0.6f : 0.66f), 0xC91A09);
    }
    mb_box(&mb, v3(0.0f, 0.24f, -0.52f), v3(0.42f, 0.3f, -0.47f), 0x2a2a30); /* the boom */
    mb_box(&mb, v3(0.38f, 0.2f, -0.5f), v3(0.5f, 0.32f, -0.3f), 0x2a2a30);
    m = mb_finish(&mb, "headset");
    return m;
}
/* (f, u, s): forward / up / sideways in the figure -> the chest bone's own axes (ax: which local axis, sg: its sign) */
static void armor_box(MeshBuilder *mb, const int ax[3], const f32 sg[3], Vec3 lo, Vec3 hi, u32 rgb) {
    f32 l[3] = {lo.x, lo.y, lo.z}, h[3] = {hi.x, hi.y, hi.z}, a[3], b[3];
    for (int k = 0; k < 3; k++) {
        f32 p = sg[k] * l[k], q = sg[k] * h[k];
        a[ax[k]] = MIN(p, q), b[ax[k]] = MAX(p, q);
    }
    mb_box(mb, v3(a[0], a[1], a[2]), v3(b[0], b[1], b[2]), rgb);
}
Model *actor_armor_model(const Actor *a, Arena *ar, int *bone) {
    int cb = a->b_upright[1] >= 0 ? a->b_upright[1] : a->b_waist;
    if (cb < 0 || !a->model || !a->skel) return NULL;
    /* which of the bone's axes point forward (model x), up (y), sideways (z) when he stands */
    const Mat4 *sb = standing_bones(a), *M = &sb[cb];
    int ax[3];
    f32 sg[3];
    for (int k = 0; k < 3; k++) { /* (column c of M: local axis c in model space; row k: its model-space x / y / z) */
        int best = 0;
        for (int c = 1; c < 3; c++) if (fabsf(M->m[c * 4 + k]) > fabsf(M->m[best * 4 + k])) best = c;
        ax[k] = best, sg[k] = M->m[best * 4 + k] < 0 ? -1.0f : 1.0f;
    }
    if (ax[0] == ax[1] || ax[1] == ax[2] || ax[0] == ax[2]) return NULL;
    /* the chest's vertices in (f, u, s) */
    f32 ps = 1.0f / (f32)(1 << a->model->h->pos_frac), lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    u64 body = 0; /* the chest and the bones it hangs from (waist, hips: the torso's lower half, the coat), into the chest's space */
    for (int q = cb; q >= 0 && q < a->skel->nbones && q < 64; q = a->skel->bones[q].parent)
        if (!((a->leg_mask >> q) & 1)) body |= 1ull << q;
    for (u32 k = 0; k < a->model->h->nverts; k++) {
        const BrmVert *v = &a->model->verts[k];
        if (v->bone >= 64 || !((body >> v->bone) & 1)) continue;
        Vec3 q0 = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
        if (v->bone != cb) q0 = m4_inv_point(&sb[cb], m4_point(&sb[v->bone], q0));
        f32 p[3] = {q0.x, q0.y, q0.z};
        for (int q = 0; q < 3; q++) { f32 x = sg[q] * p[ax[q]]; lo[q] = MIN(lo[q], x); hi[q] = MAX(hi[q], x); }
    }
    if (lo[0] > hi[0]) return NULL;
    f32 W = hi[2] - lo[2], H = hi[1] - lo[1], D = hi[0] - lo[0], e = 0.07f * W, fm = (lo[0] + hi[0]) * 0.5f, sm = (lo[2] + hi[2]) * 0.5f;
    f32 ext = 0.5f;
    for (int q = 0; q < 3; q++) ext = MAX(ext, MAX(fabsf(lo[q]), fabsf(hi[q])) + 0.4f * W);
    MeshBuilder mb;
    if (!mb_begin(&mb, ar, ext)) return NULL;
    const u32 SIL = 0x98a0ac, DARK = 0x5a626e, LIGHT = 0xb4bcc8, GOLD = 0xF2CD37; /* (16-12: greyer - it looked white) */
    const f32 bot = lo[1] + 0.3f * H; /* (16-12: shorter - it went down over the coat's tails) */
    armor_box(&mb, ax, sg, v3(lo[0] - e, bot + 0.04f * H, lo[2] - e), v3(hi[0] + e, hi[1] + 0.02f * H, hi[2] + e), SIL); /* the breastplate */
    armor_box(&mb, ax, sg, v3(lo[0] - 1.4f * e, bot, lo[2] - 1.4f * e), v3(hi[0] + 1.4f * e, bot + 0.12f * H, hi[2] + 1.4f * e), DARK); /* its rim at the belt */
    armor_box(&mb, ax, sg, v3(fm - 0.5f * D - e, hi[1] - 0.05f * H, sm - 0.3f * W), v3(fm + 0.5f * D + e, hi[1] + 0.06f * H, sm + 0.3f * W), DARK); /* the collar */
    for (int sd = -1; sd <= 1; sd += 2) { /* the shoulder pads, out over the arms */
        f32 s0 = sd < 0 ? lo[2] - 0.22f * W : hi[2] - 0.12f * W, s1 = sd < 0 ? lo[2] + 0.12f * W : hi[2] + 0.22f * W;
        armor_box(&mb, ax, sg, v3(fm - 0.62f * D, hi[1] - 0.2f * H, s0), v3(fm + 0.62f * D, hi[1] + 0.08f * H, s1), LIGHT);
        armor_box(&mb, ax, sg, v3(fm - 0.66f * D, hi[1] - 0.3f * H, s0 - 0.03f * W), v3(fm + 0.66f * D, hi[1] - 0.2f * H, s1 + 0.03f * W), DARK);
    }
    f32 fr = hi[0] + e; /* a gold cross on the front */
    armor_box(&mb, ax, sg, v3(fr, bot + 0.18f * H, sm - 0.06f * W), v3(fr + 0.03f * W, hi[1] - 0.15f * H, sm + 0.06f * W), GOLD);
    armor_box(&mb, ax, sg, v3(fr, hi[1] - 0.48f * H, sm - 0.25f * W), v3(fr + 0.03f * W, hi[1] - 0.36f * H, sm + 0.25f * W), GOLD);
    *bone = cb;
    if (plat_getenv("BRW_LOGARMOR")) LOG("armor model: bone %d (%s), f %.2f..%.2f u %.2f..%.2f s %.2f..%.2f, axes %d%d%d", cb, a->skel->bones[cb].name, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], ax[0], ax[1], ax[2]);
    return mb_finish(&mb, "armor");
}
/* 19-12 (the player's Blacktron mutant): a copy of the figure's body with one side gone green - its arm (and hand) and its leg
 * lime green, the other arm dark - and a second green arm under the first (a copy of that arm, moved down the side: it swings with
 * it). Colours multiply the baked vertex light, so the body's texture should be white where they go (BODY_BLACKTRON_MUT). side: 1 =
 * the figure's right (r_sh / r_th - the photo's green side) */
static int bone_under(const Skeleton *sk, int b, int top) {
    for (int q = b; q >= 0 && q < sk->nbones; q = sk->bones[q].parent) if (q == top) return 1;
    return 0;
}
static u8 mulc(u8 v, u32 rgb, int sh) { return (u8)((v * ((rgb >> sh) & 255) + 127) / 255); }
Model *actor_mutant_model(const Actor *a, Arena *ar, int side, u32 green, u32 dark, int parts) {
    const Model *src = a->model;
    if (!src || !a->skel) return NULL;
    int arm = a->b_shoulder[side ? 1 : 0], arm2 = a->b_shoulder[side ? 0 : 1], leg = a->b_thigh[side ? 1 : 0];
    if (arm < 0 || arm2 < 0 || leg < 0) return NULL;
    const BrmHeader *h = src->h;
    const Skeleton *sk = a->skel;
    u32 nv = h->nverts, ni = h->nidx;
    enum { MAXV = 8192 }; /* (19-12: scratch outside the arena - the clothes shop's / barracks' small figure arenas) */
    static u8 in_arm[MAXV];
    static u32 remap[MAXV];
    if (nv > MAXV) return NULL;
    u32 extra_v = 0, extra_i = 0;
    for (u32 k = 0; k < nv; k++) {
        in_arm[k] = (parts & 1) && bone_under(sk, src->verts[k].bone, arm);
        extra_v += in_arm[k];
    }
    for (int pi = 0; pi < h->nparts; pi++)
        for (u32 t = 0; t < src->parts[pi].count; t += 3) {
            const u16 *tr = &src->idx[src->parts[pi].first + t];
            if (in_arm[tr[0]] && in_arm[tr[1]] && in_arm[tr[2]]) extra_i += 3;
        }
    if (nv + extra_v > 65535) return NULL;
    BrmHeader *nh = arena_alloc(ar, sizeof *nh, 8);
    BrmVert *v = arena_alloc(ar, (nv + extra_v) * sizeof(BrmVert), 32);
    u16 *idx = arena_alloc(ar, (ni + extra_i) * sizeof(u16), 32);
    BrmPart *np_ = arena_alloc(ar, h->nparts * sizeof(BrmPart), 8);
    Model *m = arena_alloc(ar, sizeof *m, 8);
    if (!nh || !v || !idx || !np_ || !m) return NULL;
    memcpy(v, src->verts, nv * sizeof(BrmVert));
    /* the colours */
    for (u32 k = 0; k < nv; k++) {
        int b = v[k].bone;
        u32 c = in_arm[k] || ((parts & 2) && bone_under(sk, b, leg)) ? green : (parts & 1) && bone_under(sk, b, arm2) ? dark : 0xFFFFFF;
        if (c != 0xFFFFFF) v[k].rgba[0] = mulc(v[k].rgba[0], c, 16), v[k].rgba[1] = mulc(v[k].rgba[1], c, 8), v[k].rgba[2] = mulc(v[k].rgba[2], c, 0);
    }
    /* the second arm: the first one's vertices moved down its side (in the standing pose), out a little */
    const Mat4 *sb = standing_bones(a);
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), lo = 1e9f, hi = -1e9f;
    for (u32 k = 0; k < nv; k++) {
        if (!in_arm[k]) continue;
        const BrmVert *q = &src->verts[k];
        Vec3 w = m4_point(&sb[q->bone], v3(q->pos[0] * ps, q->pos[1] * ps, q->pos[2] * ps));
        lo = MIN(lo, w.y), hi = MAX(hi, w.y);
    }
    Vec3 sh = v3(sb[arm].m[12], sb[arm].m[13], sb[arm].m[14]);
    f32 out = sh.z < 0 ? -1.0f : 1.0f;
    Vec3 off = v3(0.04f * (hi - lo), -0.20f * (hi - lo), out * 0.10f * (hi - lo)); /* (right under the first, a little out - 19-12: was -0.55, at the bottom of the body, then -0.30) */
    u32 n2 = nv;
    for (u32 k = 0; k < nv; k++) {
        if (!in_arm[k]) { remap[k] = 0xFFFFFFFFu; continue; }
        BrmVert q = src->verts[k];
        Vec3 w = v3_add(m4_point(&sb[q.bone], v3(q.pos[0] * ps, q.pos[1] * ps, q.pos[2] * ps)), off);
        Vec3 l = m4_inv_point(&sb[q.bone], w);
        q.pos[0] = q16(l.x, h->pos_frac), q.pos[1] = q16(l.y, h->pos_frac), q.pos[2] = q16(l.z, h->pos_frac);
        q.rgba[0] = mulc(q.rgba[0], green, 16), q.rgba[1] = mulc(q.rgba[1], green, 8), q.rgba[2] = mulc(q.rgba[2], green, 0);
        v[n2] = q;
        remap[k] = n2++;
    }
    /* the indices: each part's own, then its arm triangles again on the copy (the part stays one run) */
    u32 o = 0;
    for (int pi = 0; pi < h->nparts; pi++) {
        np_[pi] = src->parts[pi];
        np_[pi].first = o;
        const u16 *s0 = &src->idx[src->parts[pi].first];
        u32 c = src->parts[pi].count;
        memcpy(&idx[o], s0, c * sizeof(u16));
        o += c;
        for (u32 t = 0; t < c; t += 3)
            if (in_arm[s0[t]] && in_arm[s0[t + 1]] && in_arm[s0[t + 2]])
                idx[o++] = (u16)remap[s0[t]], idx[o++] = (u16)remap[s0[t + 1]], idx[o++] = (u16)remap[s0[t + 2]];
        np_[pi].count = o - np_[pi].first;
    }
    *nh = *h;
    nh->nverts = n2, nh->nidx = o;
    *m = *src;
    m->h = nh, m->verts = v, m->idx = idx, m->parts = np_, m->gpu = NULL;
    r_model_upload(m, ar);
    if (plat_getenv("BRW_LOGMUTANT")) LOG("mutant model: %u + %u verts (arm), %u + %u indices", nv, extra_v, ni, extra_i);
    return m;
}

/* 19-12: the mutant's breathing mask - a black mask over the mouth with a ribbed tube out to the side (head space, as the visor:
 * radius ~0.44, y 0..1, the face along +x) */
Model *actor_mask_model(Arena *ar) {
    static Model *m;
    if (m) return m;
    MeshBuilder mb;
    if (!mb_begin(&mb, ar, 1.5f)) return NULL;
    const u32 BLK = 0x1a1a1c, RIB = 0x2e2e32;
    const f32 Y = -0.05f; /* (19-12: right down at the bottom of the face) */
    mb_box(&mb, v3(0.36f, 0.10f + Y, -0.26f), v3(0.56f, 0.36f + Y, 0.26f), BLK);      /* the mask over the mouth */
    mb_box(&mb, v3(0.50f, 0.16f + Y, -0.12f), v3(0.64f, 0.32f + Y, 0.12f), RIB);      /* its snout */
    for (int r = 0; r < 5; r++) {                                                      /* the ribbed tube, out to the side */
        f32 z0 = 0.26f + r * 0.09f;
        mb_box(&mb, v3(0.44f, 0.14f + Y, z0), v3(0.60f, 0.32f + Y, z0 + 0.06f), r & 1 ? RIB : BLK);
        mb_box(&mb, v3(0.46f, 0.16f + Y, z0 + 0.05f), v3(0.58f, 0.30f + Y, z0 + 0.09f), BLK);
    }
    { /* a round black collar following the neck (19-12: the box stuck out square behind) */
        enum { N = 14 };
        const f32 R0 = 0.30f, R1 = 0.43f, Y0 = 0.02f, Y1 = 0.12f;
        f32 uv[8] = {0};
        for (int i = 0; i < N; i++) {
            f32 a0 = 6.2831853f * i / N, a1 = 6.2831853f * (i + 1) / N;
            f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
            Vec3 w[4] = {v3(c0 * R1, Y0, s0 * R1), v3(c1 * R1, Y0, s1 * R1), v3(c1 * R1, Y1, s1 * R1), v3(c0 * R1, Y1, s0 * R1)};
            Vec3 t[4] = {v3(c0 * R0, Y1, s0 * R0), v3(c0 * R1, Y1, s0 * R1), v3(c1 * R1, Y1, s1 * R1), v3(c1 * R0, Y1, s1 * R0)};
            u32 cw[4] = {BLK, BLK, BLK, BLK}, ct[4] = {RIB, RIB, RIB, RIB};
            mb_quad4(&mb, w, uv, cw);
            Vec3 w2[4] = {w[0], w[3], w[2], w[1]};
            mb_quad4(&mb, w2, uv, cw);
            mb_quad4(&mb, t, uv, ct);
            Vec3 t2[4] = {t[0], t[3], t[2], t[1]};
            mb_quad4(&mb, t2, uv, ct);
        }
    }
    mb_box(&mb, v3(-0.46f, 0.70f, -0.29f), v3(0.31f, 1.02f, 0.29f), BLK);    /* a low black mohawk over the middle of the head, just wider than the stud */
    m = mb_finish(&mb, "mutant mask");
    return m;
}

Model *actor_cap_model(Arena *ar, u32 rgb) {
    static struct { u32 rgb; Model *m; } cache[14];
    static int n;
    for (int i = 0; i < n; i++) if (cache[i].rgb == rgb) return cache[i].m;
    if (n >= 14) return NULL;
    MeshBuilder mb;
    if (!mb_begin(&mb, ar, 1.5f)) return NULL;
    f32 cr = (f32)((rgb >> 16) & 255), cg = (f32)((rgb >> 8) & 255), cb = (f32)(rgb & 255);
#define CAPC(l) ((u32)MIN(255.0f, cr * (l)) << 16 | (u32)MIN(255.0f, cg * (l)) << 8 | (u32)MIN(255.0f, cb * (l)))
    const f32 R = 0.50f, Y0 = 0.64f, H = 0.47f;
    f32 uv[8] = {0};
    /* round 69e: CAP_DANNEBROG = red with the Danish flag's white cross on the dome (not the peak): a band round it and an upright
     * bar (constant width, through the front a little to the figure's right and over the top) - the grid has rows/columns on the
     * cross's edges so they are straight */
    const u32 key = rgb;
    int flag = rgb == CAP_DANNEBROG;
    static const u32 camo[5] = {0x66743F, 0xA39668, 0x6A4E34, 0x66743F, 0x3E4428};
    const int army = rgb == CAP_CAMO;
    if (army) rgb = 0x5E6B3A, cr = 94, cg = 107, cb = 58;
    if (flag) rgb = 0xC8102E, cr = 200, cg = 16, cb = 46;
    const f32 E0 = 0.35f, E1 = 0.64f, A0 = 0.45f, W = 0.075f;
    f32 az[80], el[32];
    int na = 0, ne = 0;
    for (int i = 0; i < (flag ? 72 : 18); i++) az[na++] = 6.2831853f * i / (flag ? 72 : 18);
    for (int j = 0; j <= (flag ? 18 : 6); j++) el[ne++] = 1.5707963f * j / (flag ? 18 : 6);
    if (flag) el[ne++] = E0, el[ne++] = E1;
    for (int i = 1; i < na; i++) for (int k = i; k > 0 && az[k] < az[k - 1]; k--) { f32 t = az[k]; az[k] = az[k - 1]; az[k - 1] = t; }
    for (int i = 1; i < ne; i++) for (int k = i; k > 0 && el[k] < el[k - 1]; k--) { f32 t = el[k]; el[k] = el[k - 1]; el[k - 1] = t; }
    Vec3 fn = v3(-sinf(A0), 0, cosf(A0)); /* (the upright bar's plane normal) */
    for (int i = 0; i < na; i++) /* the dome (+ a short band down to 0.61 under it) */
        for (int j = -1; j < ne - 1; j++) {
            Vec3 q[4];
            u32 c[4];
            f32 a0 = az[i], a1 = i + 1 < na ? az[i + 1] : az[0] + 6.2831853f;
            Vec3 mid = v3(0, 0, 0);
            if (army) { /* a patch of colour per two faces */
                u32 h = (u32)((i >> 1) + (j >> 1) * 5 + 3) * 2654435761u, c5 = camo[(h >> 24) % 5];
                cr = (f32)(c5 >> 16), cg = (f32)((c5 >> 8) & 255), cb = (f32)(c5 & 255);
            }
            for (int k = 0; k < 4; k++) {
                int jj = j + (k >= 2);
                f32 a = (k == 1 || k == 2) ? a1 : a0, e = jj < 0 ? 0.0f : el[jj];
                f32 y = jj < 0 ? 0.61f : Y0 + sinf(e) * H, r = cosf(e) * R;
                q[k] = v3(cosf(a) * r, y, sinf(a) * r);
                mid = v3_add(mid, v3_scale(q[k], 0.25f));
                f32 l = 0.62f + 0.38f * sinf(e) + 0.08f * cosf(a); /* (lighter on top and towards the front) */
                c[k] = CAPC(l);
            }
            if (flag && j >= 0) {
                f32 em = 0.5f * (el[j] + el[j + 1]);
                if (em > E0 && em < E1)
                    for (int k = 0; k < 4; k++) {
                        f32 l = (f32)((c[k] >> 16) & 255) / 200.0f;
                        u32 w = (u32)MIN(255.0f, 244.0f * (0.75f + 0.25f * l));
                        c[k] = w << 16 | w << 8 | w;
                    }
            }
            mb_quad4(&mb, q, uv, c);
        }
    if (army) cr = 94, cg = 107, cb = 58;
    if (flag) { /* the upright bar: its own strip just outside the dome, made along the bar (a great circle through d and up), so both
                 * edges are exactly straight (coloured by the dome's grid they came out in steps) - down the short band at both ends */
        Vec3 d = v3(cosf(A0), 0, sinf(A0));
        const f32 S = W / R, K = 1.006f; /* (half width on the unit sphere; a hair outside the dome) */
        enum { NT = 40, NS = 2 };
        for (int t = 0; t < NT; t++)
            for (int k = 0; k < NS; k++) {
                Vec3 q[4];
                u32 c[4];
                for (int m = 0; m < 4; m++) {
                    f32 a = 3.1415927f * (f32)(t + (m >= 2)) / NT, sv = -S + 2.0f * S * (f32)(k + (m == 1 || m == 2)) / NS;
                    f32 ca = sqrtf(1.0f - sv * sv);
                    Vec3 u = v3_add(v3_add(v3_scale(d, ca * cosf(a)), v3(0, ca * sinf(a), 0)), v3_scale(fn, sv));
                    q[m] = v3(u.x * R * K, Y0 + u.y * H * K, u.z * R * K);
                    u32 w = (u32)MIN(255.0f, 244.0f * (0.85f + 0.15f * u.y));
                    c[m] = w << 16 | w << 8 | w;
                }
                mb_quad4(&mb, q, uv, c);
            }
        for (int e = 0; e < 2; e++) /* the short band under the dome (0.61 .. Y0) at the front and the back end */
            for (int k = 0; k < NS; k++) {
                Vec3 q[4];
                u32 c[4];
                for (int m = 0; m < 4; m++) {
                    f32 sv = -S + 2.0f * S * (f32)(k + (m == 1 || m == 2)) / NS, ca = sqrtf(1.0f - sv * sv);
                    Vec3 u = v3_add(v3_scale(d, e ? -ca : ca), v3_scale(fn, sv));
                    q[m] = v3(u.x * R * K, m >= 2 ? Y0 : 0.61f, u.z * R * K);
                    c[m] = 0xC8C8C8;
                }
                if (e) { Vec3 t0 = q[1]; q[1] = q[3]; q[3] = t0; }
                mb_quad4(&mb, q, uv, c);
            }
    }
    { /* the peak: between the dome's front half and a rounded outer edge, 0.035 thick, sloping down a little */
        enum { NP = 12 };
        for (int i = 0; i < NP; i++) {
            f32 a0 = -1.5707963f + 3.1415927f * i / NP, a1 = -1.5707963f + 3.1415927f * (i + 1) / NP;
            Vec3 in0 = v3(cosf(a0) * R, Y0 + 0.005f, sinf(a0) * R), in1 = v3(cosf(a1) * R, Y0 + 0.005f, sinf(a1) * R);
            Vec3 o0 = v3(0.2f + cosf(a0) * 0.68f, Y0 + 0.005f - 0.06f * cosf(a0), sinf(a0) * 0.52f);
            Vec3 o1 = v3(0.2f + cosf(a1) * 0.68f, Y0 + 0.005f - 0.06f * cosf(a1), sinf(a1) * 0.52f);
            Vec3 t[4] = {in0, o0, o1, in1};
            u32 ct[4] = {CAPC(0.95f), CAPC(1.0f), CAPC(1.0f), CAPC(0.95f)};
            mb_quad4(&mb, t, uv, ct);
            Vec3 b[4] = {in0, in1, v3(o1.x, o1.y - 0.035f, o1.z), v3(o0.x, o0.y - 0.035f, o0.z)};
            b[0].y -= 0.035f, b[1].y -= 0.035f;
            u32 cb2[4] = {CAPC(0.5f), CAPC(0.5f), CAPC(0.55f), CAPC(0.55f)};
            mb_quad4(&mb, b, uv, cb2);
            Vec3 e[4] = {o0, v3(o0.x, o0.y - 0.035f, o0.z), v3(o1.x, o1.y - 0.035f, o1.z), o1};
            u32 ce[4] = {CAPC(0.75f), CAPC(0.7f), CAPC(0.7f), CAPC(0.75f)};
            mb_quad4(&mb, e, uv, ce);
        }
    }
    mb_box(&mb, v3(-0.035f, Y0 + H - 0.01f, -0.035f), v3(0.035f, Y0 + H + 0.025f, 0.035f), CAPC(0.9f)); /* the button */
#undef CAPC
    Model *m = mb_finish(&mb, "cap");
    if (m) cache[n].rgb = key, cache[n++].m = m;
    return m;
}

/* 19-12 (the clothes shop as the barracks - hair and helmets on Redbeard too): the racing helmet of a figure with a
 * swappable head (rr1: the 'helmetrr' material on its helmet bone) as a model of its own in our head's space (like the cap),
 * textured with `tex` (0: its own). The rr1 draws our head at 1.5 x and the helmet at helmet_over 1.03 round the same bone. */
Model *actor_helmet_model(Arena *ar, const Actor *src, u32 tex) {
    const Model *dm = src->model;
    if (!dm || src->b_head < 0) return NULL;
    const BrmHeader *h = dm->h;
    int hm = -1;
    for (int i = 0; i < h->nmats && hm < 0; i++) if (strstr(dm->mats[i].tex, "helmetrr")) hm = i;
    if (hm < 0) return NULL;
    u32 nv = 0, ni = 0;
    for (u16 p = 0; p < h->nparts; p++) if (dm->parts[p].mat == hm) ni += dm->parts[p].count;
    if (!ni) return NULL;
    static u16 map[65535];
    memset(map, 0xff, sizeof map);
    u16 *idx = (u16 *)arena_alloc(ar, sizeof(u16) * ni, 32);
    BrmVert *v = (BrmVert *)arena_alloc(ar, sizeof(BrmVert) * ni, 32); /* (at most one per index) */
    BrmHeader *nh = (BrmHeader *)arena_alloc(ar, sizeof *nh, 8);
    BrmPart *part = (BrmPart *)arena_alloc(ar, sizeof *part, 4);
    BrmMat *mat = (BrmMat *)arena_alloc(ar, sizeof *mat, 4);
    u32 *tx = (u32 *)arena_alloc(ar, sizeof(u32), 4);
    Model *m = (Model *)arena_alloc(ar, sizeof *m, 8);
    if (!idx || !v || !nh || !part || !mat || !tx || !m) return NULL;
    const f32 k = 1.03f / 1.5f;
    u32 n = 0;
    for (u16 p = 0; p < h->nparts; p++) {
        if (dm->parts[p].mat != hm) continue;
        for (u32 t = dm->parts[p].first; t < dm->parts[p].first + dm->parts[p].count; t++) {
            u16 o = dm->idx[t];
            if (map[o] == 0xffff) {
                v[nv] = dm->verts[o];
                for (int c = 0; c < 3; c++) v[nv].pos[c] = (s16)lrintf((f32)v[nv].pos[c] * k);
                v[nv].bone = 0;
                map[o] = (u16)nv++;
            }
            idx[n++] = map[o];
        }
    }
    *nh = *h;
    nh->nverts = nv, nh->nidx = n, nh->nparts = 1, nh->nmats = 1;
    for (int c = 0; c < 3; c++) nh->bmin[c] *= k, nh->bmax[c] *= k;
    nh->radius *= k;
    *mat = dm->mats[hm];
    *tx = tex ? tex : dm->tex[hm];
    memset(part, 0, sizeof *part);
    part->count = n;
    *m = *dm;
    m->h = nh, m->mats = mat, m->parts = part, m->verts = v, m->idx = idx, m->tex = tx, m->gpu = NULL;
    r_model_upload(m, ar);
    return m;
}

/* round 58: the Blacktron visor - a curved see-through neon-green shell in front of our head (head space: radius 0.44, y 0..1,
 * the face along +x), from the chin up over the forehead, both sides drawn */
Model *actor_visor_model(Arena *ar) {
    static Model *m;
    if (m) return m;
    MeshBuilder mb;
    if (!mb_begin(&mb, ar, 1.5f)) return NULL;
    mb.alpha_rgb = 1;
    enum { NA = 12, NE = 8 };
    const f32 A = 1.35f, E0 = -0.78f, E1 = 1.15f, RX = 0.60f, RY = 0.50f, CY = 0.52f;
    for (int i = 0; i < NA; i++)
        for (int j = 0; j < NE; j++) {
            Vec3 q[4];
            u32 c[4];
            for (int k = 0; k < 4; k++) {
                int ii = i + (k == 1 || k == 2), jj = j + (k >= 2);
                f32 az = -A + 2.0f * A * ii / NA, el = E0 + (E1 - E0) * jj / NE;
                q[k] = v3(cosf(el) * cosf(az) * RX, CY + sinf(el) * RY, cosf(el) * sinf(az) * RX);
                f32 lit = 0.75f + 0.25f * (f32)jj / NE; /* (lighter towards the top) */
                c[k] = 0x70000000u | ((u32)(190 * lit) << 16) | ((u32)(255 * lit) << 8) | (u32)(40 * lit);
            }
            f32 uv[8] = {0};
            mb_quad4(&mb, q, uv, c);
            Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
            u32 c2[4] = {c[0], c[3], c[2], c[1]};
            mb_quad4(&mb, q2, uv, c2);
        }
    m = mb_finish(&mb, "visor");
    return m;
}

/* 20-12: only a racer's hat, cut from its head, for our own head with the face one picked (clothes shop / barracks).
 * In the head bone's own space every racer head is the same: a cylinder round the bone, r ~0.70, y 0..1.0, looking along +x.
 * A triangle inside it (or a face-texture triangle close to it) is the head and goes; the rest is the hat. Our head (head.brm:
 * 0.88 wide, the cylinder up to ~0.8) is smaller: x 0.44/0.64 and lifted 0.1. Checked for all racers in temp/hatte.html. */
Model *actor_driver_hat_only(Arena *ar, const char *root, const char *prefix) {
    char mp[96], sp[96];
    snprintf(mp, sizeof mp, "gamedata/common/%spelvis.brm", prefix);
    snprintf(sp, sizeof sp, "gamedata/common/%spelvis.brs", prefix);
    Model *dm = model_load(ar, root, mp);
    Skeleton *ds = dm ? skel_load(ar, root, sp) : NULL;
    if (!ds) return NULL;
    int hb = skel_find_bone(ds, "head");
    if (hb < 0) return NULL;
    const BrmHeader *h = dm->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), us = 1.0f / (f32)(1 << h->uv_frac);
    const f32 S = 0.44f / 0.64f, LIFT = 0.1f;
    MeshBuilder mb;
    if (!mb_begin(&mb, ar, 2.5f)) return NULL;
    int n = 0, cut = 0;
    for (u16 p = 0; p < h->nparts; p++) {
        int tx = (dm->mats[dm->parts[p].mat].flags & MAT_TEXTURED) != 0;
        mb_texture(&mb, tx ? dm->tex[dm->parts[p].mat] : 0);
        for (u32 t = dm->parts[p].first; t + 2 < dm->parts[p].first + dm->parts[p].count + 0; t += 3) {
            u16 k3[3] = {dm->idx[t], dm->idx[t + 1], dm->idx[t + 2]};
            if (dm->verts[k3[0]].bone != hb) continue;
            Vec3 q[3], c = v3(0, 0, 0);
            f32 uv[6], fu = 0, fv = 0;
            u32 rgb[3];
            int inside = 1, small = 1;
            for (int j = 0; j < 3; j++) {
                const BrmVert *v = &dm->verts[k3[j]];
                q[j] = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
                f32 r = sqrtf(q[j].x * q[j].x + q[j].z * q[j].z);
                if (r > 0.73f || q[j].y < -0.05f || q[j].y > 1.06f) inside = 0;
                if (r > 0.36f || q[j].y > 1.32f) small = 0; /* (the stud on top) */
                c = v3_add(c, v3_scale(q[j], 1.0f / 3.0f));
                uv[j * 2] = v->uv[0] * us, uv[j * 2 + 1] = v->uv[1] * us;
                fu += uv[j * 2] / 3.0f, fv += uv[j * 2 + 1] / 3.0f;
                rgb[j] = ((u32)v->rgba[0] << 16) | ((u32)v->rgba[1] << 8) | v->rgba[2];
            }
            /* (the face quarter of the atlas - lower right - just outside the cylinder: a nose / moustache piece) */
            if (tx && fu >= 0.5f && fv < 0.5f && sqrtf(c.x * c.x + c.z * c.z) <= 0.85f && c.y <= 1.1f) inside = 1;
            if (inside || small) { cut++; continue; }
            for (int j = 0; j < 3; j++) q[j] = v3(q[j].x * S, q[j].y * S + LIFT, q[j].z * S);
            mb_tri(&mb, q, uv, rgb);
            n++;
        }
    }
    if (TESTENV("BRW_LOGDESIGN")) LOG("driver hat only %s: %d triangles kept, %d (the head) cut", prefix, n, cut);
    return n ? mb_finish(&mb, "racer hat") : NULL;
}

/* 24-12: the original driver builder's own hats, hair and helmets (ripped from ICB_CHAR.GCB, one model each). As in LR
 * (DriverModelBuilder::CopyGroupsUntilFace puts the hat model, its own head included, in place of the body's head) each
 * comes with the head made for it (<name>_head.brm: LR's head cut off under the hat, the face on its own UVs; a helmet:
 * only the neck). LR units -> our head space: 1/1.5, the scale the rr1 figure's helmet bone draws a head at - our
 * custom/head.brm is LR's bare head at that scale too (tools/head/make_head.py). */
#define PART_HAT_S (1.0f / 1.5f)
#define PART_HAT_LIFT_UP 0.07f
Model *actor_part_hat(Arena *ar, const char *root, const char *name) {
    char p[96];
    snprintf(p, sizeof p, "menudata/partdb/hats/%s.brm", name);
    /* (the king's crown and the officer's hat came down over the eyes on our figures: a little higher) */
    f32 lift = !strcmp(name, "rk_hat") || !strcmp(name, "al_hat") ? PART_HAT_LIFT_UP : 0.0f;
    return model_load_xf(ar, root, p, PART_HAT_S, PART_HAT_S, lift);
}
Model *actor_part_head(Arena *ar, const char *root, const char *name) {
    char p[96];
    snprintf(p, sizeof p, "menudata/partdb/hats/%s_head.brm", name);
    return model_load_head(ar, root, p, PART_HAT_S, NECK_DOWN);
}
int actor_part_hat_exists(const char *root, const char *name) {
    char p[256];
    snprintf(p, sizeof p, "%s/menudata/partdb/hats/%s.brm", root, name);
    return arena_file_size(p) > 0;
}
/* the part on a figure that has its head already (give_head / actor_set_head_any: placed, face chosen) - the hat in
 * Actor.cap and the head swapped for the part's own (same space, the face texture swapped in as before) */
int actor_wear_part(Actor *a, Arena *ar, const char *root, const char *name) {
    Model *hat = actor_part_hat(ar, root, name);
    if (!hat) return 0;
    Model *hd = a->head ? actor_part_head(ar, root, name) : NULL;
    a->cap = hat;
    if (hd) a->head = hd, a->head_capsp = 1;
    return 1;
}

Model *actor_driver_hat(Arena *ar, const char *root, const char *prefix) {
    char mp[96], sp[96];
    snprintf(mp, sizeof mp, "gamedata/common/%spelvis.brm", prefix);
    snprintf(sp, sizeof sp, "gamedata/common/%spelvis.brs", prefix);
    Model *dm = model_load(ar, root, mp);
    Skeleton *ds = dm ? skel_load(ar, root, sp) : NULL;
    if (!ds) return NULL;
    int hb = skel_find_bone(ds, "head");
    if (hb < 0) return NULL;
    static BonePose pose[MAX_BONES];
    static Mat4 db[MAX_BONES];
    skel_sample(ds, skel_find_clip(ds, "default"), 0.0f, pose);
    skel_world(ds, pose, db);
    const BrmHeader *h = dm->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), us = 1.0f / (f32)(1 << h->uv_frac);
    #define DH_P(k) m4_point(&db[dm->verts[k].bone < ds->nbones ? dm->verts[k].bone : 0], \
        v3(dm->verts[k].pos[0] * ps, dm->verts[k].pos[1] * ps, dm->verts[k].pos[2] * ps))
    /* the bare head (untextured, on the head bone): where our head goes */
    Vec3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f);
    for (u16 p = 0; p < h->nparts; p++) {
        if (dm->mats[dm->parts[p].mat].flags & MAT_TEXTURED) continue;
        for (u32 t = dm->parts[p].first; t < dm->parts[p].first + dm->parts[p].count; t++) {
            u16 k = dm->idx[t];
            if (dm->verts[k].bone != hb) continue;
            Vec3 q = DH_P(k);
            lo = v3(MIN(lo.x, q.x), MIN(lo.y, q.y), MIN(lo.z, q.z)), hi = v3(MAX(hi.x, q.x), MAX(hi.y, q.y), MAX(hi.z, q.z));
        }
    }
    if (lo.x > hi.x) return NULL;
    Vec3 c = v3((lo.x + hi.x) * 0.5f, lo.y, (lo.z + hi.z) * 0.5f);
    f32 s = 0.44f / MAX(0.01f, (hi.z - lo.z) * 0.5f); /* (its width = ours) */
    /* which way it looks: from the head's middle out to the mask (the gear sticks out most in front) - turned so it looks along +x like
     * our head (the drivers' heads do not all look the same way) */
    Vec3 fc = v3(0, 0, 0);
    f32 fw = 0;
    for (u16 p = 0; p < h->nparts; p++) {
        if (!(dm->mats[dm->parts[p].mat].flags & MAT_TEXTURED)) continue;
        for (u32 t = dm->parts[p].first; t < dm->parts[p].first + dm->parts[p].count; t++) {
            u16 k = dm->idx[t];
            if (dm->verts[k].bone != hb) continue;
            Vec3 q = v3_sub(DH_P(k), c);
            f32 r = q.x * q.x + q.z * q.z;
            if (q.y < (hi.y - lo.y) * 0.8f) fc = v3_add(fc, v3_scale(v3(q.x, 0, q.z), r)), fw += r; /* (below the feathers) */
        }
    }
    f32 ang = fw > 0 ? atan2f(fc.z, fc.x) : 0.0f, ca = cosf(ang), sa = sinf(ang);
    { /* sideways: the gear's own middle (King Kahuka's bare head is not under the middle of his mask) */
        f32 zl = 1e9f, zh = -1e9f;
        for (u16 p = 0; p < h->nparts; p++) {
            if (!(dm->mats[dm->parts[p].mat].flags & MAT_TEXTURED)) continue;
            for (u32 t = dm->parts[p].first; t < dm->parts[p].first + dm->parts[p].count; t++) {
                u16 k = dm->idx[t];
                if (dm->verts[k].bone != hb) continue;
                Vec3 q = v3_sub(DH_P(k), c);
                f32 z = -q.x * sa + q.z * ca;
                zl = MIN(zl, z), zh = MAX(zh, z);
            }
        }
        f32 mz = (zl + zh) * 0.5f;
        if (TESTENV("BRW_LOGDESIGN")) LOG("driver hat %s: sideways %.2f..%.2f (middle %.2f), bare head %.2f..%.2f", prefix, zl, zh, mz, lo.z - c.z, hi.z - c.z);
        c = v3_add(c, v3(-sa * mz, 0, ca * mz));
    }
    MeshBuilder mb;
    mb_begin(&mb, ar, 4.0f);
    int n = 0;
    for (u16 p = 0; p < h->nparts; p++) {
        const BrmMat *mt = &dm->mats[dm->parts[p].mat];
        if (!(mt->flags & MAT_TEXTURED)) continue;
        mb_texture(&mb, dm->tex[dm->parts[p].mat]);
        for (u32 t = dm->parts[p].first; t + 2 < dm->parts[p].first + dm->parts[p].count + 0; t += 3) {
            u16 k3[3] = {dm->idx[t], dm->idx[t + 1], dm->idx[t + 2]};
            if (dm->verts[k3[0]].bone != hb) continue;
            Vec3 q[3];
            f32 uv[6];
            u32 rgb[3];
            for (int j = 0; j < 3; j++) {
                const BrmVert *v = &dm->verts[k3[j]];
                Vec3 r = v3_sub(DH_P(k3[j]), c);
                q[j] = v3_scale(v3(r.x * ca + r.z * sa, r.y, -r.x * sa + r.z * ca), s); /* (rotated by -ang about y: its front to +x) */
                uv[j * 2] = v->uv[0] * us, uv[j * 2 + 1] = v->uv[1] * us;
                rgb[j] = ((u32)v->rgba[0] << 16) | ((u32)v->rgba[1] << 8) | v->rgba[2];
            }
            mb_tri(&mb, q, uv, rgb);
            n++;
        }
    }
    #undef DH_P
    if (TESTENV("BRW_LOGDESIGN")) LOG("driver hat %s: %d triangles, head %.2f..%.2f high, scale %.2f, front %.0f deg", prefix, n, lo.y, hi.y, s, ang * 57.3f);
    return n ? mb_finish(&mb, "driver hat") : NULL;
}
