/* 19-12: Rødskæg Børnehave - the children, the pedagogue and the glass (see kindergarten.h) */
#include <math.h>
#include <stdio.h>

#include "kindergarten.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "../platform/platform.h"

#define KG_KIDS 8
#define KG_NEAR 75.0f  /* figures made within this (and taken away beyond KG_FAR) */
#define KG_FAR 95.0f
#define KG_LINES 4

static struct {
    int ok, on, slot[KG_KIDS + 1]; /* (slot[KG_KIDS] = the pedagogue) */
    f32 wander_t[KG_KIDS + 1], say_t, excite_t, paed_said;
    Model *glass; Vec3 glass_org; Arena *ar;
    Sound *baby[KG_LINES], *paed;
    int last_line;
} K;

/* free spots on the carpet (local: x across, z back; the glass at z -10) - away from the blocks, the slide, the ship, the tables */
static const f32 k_spot[][2] = {{-13, -6}, {-10, 0}, {-11, 4}, {-4, -6}, {-3, 0}, {-2, 3}, {2, -6}, {3, 1}, {4, 4}, {9, -6}, {11, -1},
                                {13, 3}, {-7, 1}, {7, 1}, {-1, -8}, {13, -7}};
#define KG_NSPOTS ((int)(sizeof k_spot / sizeof k_spot[0]))

void kindergarten_init(Arena *a, const char *root) {
    K.ar = a;
    static const char *lines[KG_LINES] = {"sfx/voice_baby_dad.bra", "sfx/voice_baby_guga.bra", "sfx/voice_baby_hi.bra", "sfx/voice_baby_arrr.bra"};
    for (int i = 0; i < KG_LINES; i++) K.baby[i] = snd_load(a, root, lines[i]);
    K.paed = snd_load(a, root, "sfx/voice_teacher_look.bra");
    for (int i = 0; i <= KG_KIDS; i++) K.slot[i] = -1;
    K.ok = 1;
}

static Vec3 kg_world(const World *w, f32 x, f32 z) {
    return v3(w->kg_c.x + w->kg_ax.x * x + w->kg_az.x * z, w->kg_c.y + 0.2f, w->kg_c.z + w->kg_ax.z * x + w->kg_az.z * z);
}
static f32 kg_yaw(const World *w, f32 dx, f32 dz) { /* yaw facing the local direction (dx, dz) (forward = (cos yaw, 0, -sin yaw)) */
    f32 wx = w->kg_ax.x * dx + w->kg_az.x * dz, wz = w->kg_ax.z * dx + w->kg_az.z * dz;
    return atan2f(-wz, wx);
}
static int kg_alive(const Peds *ps, int s) { return s >= 0 && ps->p[s].active && ps->p[s].nursery; }

static void kg_build_glass(Arena *a, const World *w) {
    MeshBuilder mb;
    K.glass_org = w->kg_glass[0];
    if (!mb_begin(&mb, a, 40.0f)) return;
    mb.alpha_rgb = 1;
    Vec3 q[4];
    for (int i = 0; i < 4; i++) q[i] = v3_sub(w->kg_glass[i], K.glass_org);
    mb_quad(&mb, q[0], q[1], q[2], q[3], 0x30B8E0F8, 1.0f);
    mb_quad(&mb, q[3], q[2], q[1], q[0], 0x30B8E0F8, 1.0f);
    Vec3 ax = v3_sub(q[1], q[0]), up = v3_sub(q[3], q[0]);
    f32 L = v3_len(ax);
    Vec3 ux = v3_scale(ax, 1.0f / L), uy = v3_norm(up), out = v3_scale(v3_norm(v3_cross(ux, uy)), 0.03f);
    for (int k = 0; k < 7; k++) { /* white glints (slanted streaks) so it reads as glass */
        f32 x0 = L * (0.06f + 0.14f * (f32)k), y0 = v3_len(up) * (k & 1 ? 0.55f : 0.25f), dx = 1.2f, dy = 1.6f;
        for (int sd = -1; sd <= 1; sd += 2) {
            Vec3 o = v3_scale(out, (f32)sd);
            Vec3 a0 = v3_add(v3_add(v3_add(v3_scale(ux, x0), v3_scale(uy, y0)), o), v3(0, 0, 0));
            Vec3 a1 = v3_add(a0, v3_scale(ux, 0.35f)), a2 = v3_add(a1, v3_add(v3_scale(ux, dx), v3_scale(uy, dy))), a3 = v3_add(a0, v3_add(v3_scale(ux, dx), v3_scale(uy, dy)));
            if (sd > 0) mb_quad(&mb, a0, a1, a2, a3, 0x60FFFFFF, 1.0f);
            else mb_quad(&mb, a3, a2, a1, a0, 0x60FFFFFF, 1.0f);
        }
    }
    K.glass = mb_finish(&mb, "kindergarten glass");
}

static void kg_say(const Play *p, Sound *s, f32 d, f32 pitch) {
    if (!s) return;
    f32 vol = CLAMP(1.6f - d / 30.0f, 0.0f, 1.3f);
    if (vol > 0.05f) snd_play(s, vol, pitch, 0, 0);
}

void kindergarten_update(Play *p, f32 dt) {
    World *w = p->w;
    if (!K.ok || !w->kg_on) return;
    if (!K.glass && K.ar) kg_build_glass(K.ar, w);
    Vec3 d = v3_sub(p->me, w->kg_c);
    f32 dist = sqrtf(d.x * d.x + d.z * d.z);
    if (!K.on && dist < KG_NEAR && !world_dungeon(w, p->me)) { /* make them */
        for (int i = 0; i <= KG_KIDS; i++) {
            const f32 *sp = k_spot[(i * 5 + 3) % KG_NSPOTS];
            f32 yaw = play_rnd(-3.14f, 3.14f);
            K.slot[i] = peds_spawn_nursery(p->peds, i == KG_KIDS ? 1 : 0, kg_world(w, sp[0], sp[1]), yaw);
            K.wander_t[i] = play_rnd(0.5f, 4.0f);
        }
        K.on = 1;
        LOG("kindergarten: %d children + the pedagogue (slot %d)", KG_KIDS, K.slot[KG_KIDS]);
    } else if (K.on && dist > KG_FAR) {
        peds_clear_nursery(p->peds);
        for (int i = 0; i <= KG_KIDS; i++) K.slot[i] = -1;
        K.on = 0;
    }
    if (!K.on) return;
    /* he is in front of the glass (outside, not too far): the children run to the window */
    f32 lx = d.x * w->kg_ax.x + d.z * w->kg_ax.z, lz = d.x * w->kg_az.x + d.z * w->kg_az.z;
    int front = lz < -10.5f && lz > -32.0f && fabsf(lx) < 26.0f && fabsf(p->me.y - w->kg_c.y) < 8.0f;
    if (front) K.excite_t = 3.0f; else K.excite_t -= dt;
    int excited = K.excite_t > 0;
    for (int i = 0; i <= KG_KIDS; i++) {
        int s = K.slot[i];
        if (!kg_alive(p->peds, s)) continue;
        Ped *pd = &p->peds->p[s];
        { /* 19-12 (on the 3DS a baby came out of the kindergarten): never outside the room (inside: x -16..16, z -10..10,
           * the walls 0.8 thick) - knocked through a wall, or a wall test skipped, it is put back on a free spot */
            Vec3 e = v3_sub(pd->a.pos, w->kg_c);
            f32 ex = e.x * w->kg_ax.x + e.z * w->kg_ax.z, ez = e.x * w->kg_az.x + e.z * w->kg_az.z;
            if (fabsf(ex) > 15.6f || fabsf(ez) > 9.6f || fabsf(e.y) > 6.0f) { /* (at the glass: z -8.7) */
                const f32 *sp = k_spot[(i * 5 + 3) % KG_NSPOTS];
                LOG("kindergarten: %s %d was outside (%.1f %.1f, y %.1f) - back in", i == KG_KIDS ? "the pedagogue" : "child", i, ex, ez, e.y);
                pd->a.pos = kg_world(w, sp[0], sp[1]);
                pd->a.vel = v3(0, 0, 0);
                pd->goal = pd->a.pos;
            }
        }
        if (i == KG_KIDS) { /* the pedagogue: walks about; behind the children when he is at the window */
            pd->nursery = 2;
            if (excited) {
                f32 x = CLAMP(lx, -10.0f, 10.0f);
                pd->goal = kg_world(w, x + 3.0f, -4.5f), pd->goal_yaw = kg_yaw(w, 0, -1);
            } else if ((K.wander_t[i] -= dt) < 0) {
                const f32 *sp = k_spot[(int)play_rnd(0, (f32)KG_NSPOTS - 0.01f)];
                pd->goal = kg_world(w, sp[0], sp[1]), pd->goal_yaw = play_rnd(-3.14f, 3.14f);
                K.wander_t[i] = play_rnd(4.0f, 9.0f);
            }
            continue;
        }
        if (excited) { /* a spot at the glass, spread round where he is */
            f32 x = CLAMP(lx + ((f32)i - (KG_KIDS - 1) * 0.5f) * 1.6f, -14.3f, 14.3f);
            pd->nursery = 3;
            pd->goal = kg_world(w, x, -8.7f), pd->goal_yaw = kg_yaw(w, 0, -1);
        } else {
            pd->nursery = 1;
            if ((K.wander_t[i] -= dt) < 0) { /* play: toddle to another spot */
                const f32 *sp = k_spot[(int)play_rnd(0, (f32)KG_NSPOTS - 0.01f)];
                pd->goal = kg_world(w, sp[0] + play_rnd(-1.0f, 1.0f), sp[1] + play_rnd(-1.0f, 1.0f)), pd->goal_yaw = play_rnd(-3.14f, 3.14f);
                K.wander_t[i] = play_rnd(2.0f, 7.0f);
            }
        }
    }
    /* the voices */
    if (excited && front) {
        if (!K.paed_said) { K.paed_said = 1, K.say_t = 1.2f; kg_say(p, K.paed, dist, 1.0f); }
        if ((K.say_t -= dt) < 0) {
            int l = (K.last_line + 1 + (int)play_rnd(0, KG_LINES - 1.01f)) % KG_LINES;
            K.last_line = l;
            kg_say(p, K.baby[l], dist, play_rnd(0.95f, 1.12f));
            K.say_t = play_rnd(1.6f, 3.0f);
        }
    } else if (!excited) {
        K.paed_said = 0;
        if (K.say_t > 0.8f) K.say_t = 0.8f;
    }
}

void kindergarten_draw(const Play *p) {
    if (!K.glass || !p->w->kg_on) return;
    Vec3 d = v3_sub(K.glass_org, p->eye);
    if (v3_dot(d, d) > 300.0f * 300.0f) return;
    Mat4 m = m4_translate(K.glass_org);
    r_depth_write(0);
    r_draw_model(K.glass, &m);
    r_depth_write(1);
}
