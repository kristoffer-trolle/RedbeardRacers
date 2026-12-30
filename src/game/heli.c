#include "heli.h"
#include "../asset/shapes.h"
#include "../audio/audio.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"

#define HELI_SPEED 62.0f  /* top speed (the car's is 68) */
#define HELI_CLIMB 22.0f  /* up/down speed */
#define HELI_TURN 1.9f    /* rad/s */
#define HELI_TOP 640.0f /* (round 51: up over the Ice Planet, its top is at 450) */   /* highest it goes */
#define ROTOR_Y 5.6f      /* the rotor hub above the car's bottom (over the driver's head) */
#define BODY_R 3.2f

void heli_init(HeliModels *h, Arena *a) {
    MeshBuilder mb;
    h->frame = h->blades = h->tail = NULL;
    if (mb_begin(&mb, a, 14.0f)) { /* model x = forward, y = up, z = side (as the cars) */
        static const f32 fin[5][2] = {{-11.2f, 2.9f}, {-12.3f, 5.7f}, {-13.2f, 5.7f}, {-12.7f, 2.4f}, {-12.0f, 2.2f}};
        static const f32 fl[4][2] = {{-10.6f, 0}, {-11.2f, 1.9f}, {-11.9f, 1.9f}, {-11.7f, 0}}; /* (a half of the tail plane) */
        f32 fr[4][2];
        for (int k = 0; k < 4; k++) fr[k][0] = fl[3 - k][0], fr[k][1] = -fl[3 - k][1];
        sh_rod(&mb, v3(0, 3.0f, 0), v3(0, ROTOR_Y, 0), 0.45f, 0.22f, 8, 0x6A6C70, 0);          /* mast */
        sh_rod(&mb, v3(-2.6f, 2.75f, 0), v3(-4.2f, 2.8f, 0), 0.75f, 0.58f, 9, 0x8C8E8C, 1);     /* boom mount */
        sh_rod(&mb, v3(-4.0f, 2.8f, 0), v3(-12.2f, 2.95f, 0), 0.55f, 0.24f, 8, 0xE8E6DC, 0);    /* tail boom */
        sh_rod(&mb, v3(-6.4f, 2.84f, 0), v3(-8.4f, 2.88f, 0), 0.49f, 0.42f, 8, 0xA8261C, 0);    /* red band */
        sh_prof(&mb, fin, 5, -0.14f, 0.14f, 0xA8261C, 0);                                       /* fin */
        sh_prof(&mb, fl, 4, 2.85f, 3.0f, 0xA8261C, 1), sh_prof(&mb, fr, 4, 2.85f, 3.0f, 0xA8261C, 1);
        h->frame = mb_finish(&mb, "heli frame");
    }
    if (mb_begin(&mb, a, 12.0f)) {
        sh_turn(&mb, v3(0, -0.25f, 0), 9, 0.75f, 0.85f, 0.45f, 0x8C8E8C, 0), sh_turn(&mb, v3(0, 0.2f, 0), 9, 0.85f, 0.3f, 0.35f, 0xA8261C, 1); /* hub */
        for (int k = 0; k < 4; k++) { /* four blades, narrow at the root, yellow tips */
            f32 c = k == 0 ? 1 : k == 2 ? -1 : 0, s = k == 1 ? 1 : k == 3 ? -1 : 0;
            static const f32 x[4] = {0.6f, 2.2f, 8.8f, 10.0f}, w[4] = {0.18f, 0.55f, 0.55f, 0.4f};
            for (int j = 0; j < 3; j++) {
                Vec3 p[4] = {v3(c * x[j] - s * w[j], 0.12f, s * x[j] + c * w[j]), v3(c * x[j + 1] - s * w[j + 1], 0.12f, s * x[j + 1] + c * w[j + 1]),
                             v3(c * x[j + 1] + s * w[j + 1], 0.04f, s * x[j + 1] - c * w[j + 1]), v3(c * x[j] + s * w[j], 0.04f, s * x[j] - c * w[j])};
                u32 cc = j == 2 ? 0xD9A52B : 0x2E3032;
                mb_quad(&mb, p[0], p[1], p[2], p[3], cc, 1.0f), mb_quad(&mb, p[3], p[2], p[1], p[0], cc, 0.7f);
            }
        }
        h->blades = mb_finish(&mb, "heli rotor");
    }
    if (mb_begin(&mb, a, 3.0f)) { /* tail rotor: in the x-y plane, turns about z */
        for (int k = 0; k < 2; k++) { /* two bars across each other */
            f32 q[4][2] = {{-0.2f, -2.0f}, {0.2f, -2.0f}, {0.2f, 2.0f}, {-0.2f, 2.0f}}, t[4][2];
            for (int j = 0; j < 4; j++) t[j][0] = k ? q[j][0] : -q[j][1], t[j][1] = k ? q[j][1] : q[j][0];
            sh_prof(&mb, t, 4, -0.05f, 0.05f, 0x2E3032, 0);
        }
        sh_rod(&mb, v3(0, 0, -0.16f), v3(0, 0, 0.16f), 0.3f, 0.3f, 7, 0x8C8E8C, 1);
        h->tail = mb_finish(&mb, "heli tail rotor");
    }
}

void heli_fly(Car *c, const World *w, f32 throttle, f32 steer, int up, int down, f32 smul, f32 dt) {
    f32 bm = (c->boost > 0 ? c->boost : 1.0f) * smul;
    f32 want = throttle * (throttle > 0 ? HELI_SPEED * bm : HELI_SPEED * 0.4f);
    c->speed += (want - c->speed) * MIN(1.0f, 1.4f * dt);
    c->yaw -= steer * HELI_TURN * dt * (c->on_ground ? 0.5f : 1.0f);
    f32 wvy = (up ? HELI_CLIMB : down ? -HELI_CLIMB : 0.0f) * (smul > 1.0f ? 0.5f + 0.5f * smul : 1.0f);
    c->vy += (wvy - c->vy) * MIN(1.0f, 3.0f * dt);
    if (c->on_ground && c->vy <= 0.0f) c->speed *= 1.0f - MIN(1.0f, 2.5f * dt); /* landed: no sliding along the ground */
    Vec3 f = car_forward(c);
    c->pos = v3_add(c->pos, v3(f.x * c->speed * dt, c->vy * dt, f.z * c->speed * dt));
    if (c->pos.y > HELI_TOP) { c->pos.y = HELI_TOP; c->vy = MIN(c->vy, 0.0f); }
    if (c->pos.y < w->sea_level + 1.0f) { c->pos.y = w->sea_level + 1.0f; c->vy = MAX(c->vy, 0.0f); } /* hovers over the sea */

    Vec3 body = v3_add(c->pos, v3(0, BODY_R + 0.5f, 0)), pn;
    if (world_push_sphere(w, &body, BODY_R, 0.7f, &pn)) { /* buildings, cliffs: bump and slow down */
        c->pos = v3_sub(body, v3(0, BODY_R + 0.5f, 0));
        f32 into = -(f.x * pn.x + f.z * pn.z);
        if (into > 0.3f && fabsf(c->speed) > 10.0f) c->bump = MAX(c->bump, fabsf(c->speed) * into);
        if (into > 0) c->speed *= 1.0f - into * MIN(1.0f, 6.0f * dt);
    }
    GroundHit g;
    c->on_ground = 0;
    if (world_ground(w, c->pos.x, c->pos.z, c->pos.y + 3.0f, &g) && c->pos.y <= g.y + 0.05f) {
        c->pos.y = g.y;
        c->vy = MAX(c->vy, 0.0f);
        c->on_ground = 1;
        c->surf = g.surf;
        c->up = v3_norm(v3_add(v3_scale(c->up, 0.8f), v3_scale(g.n, 0.2f)));
        c->air_time = 0;
    } else { /* in the air: nose down when flying forward, leaning into turns */
        Vec3 side = v3(-f.z, 0, f.x);
        Vec3 want_up = v3_norm(v3_add(v3(0, 1, 0), v3_add(v3_scale(f, -0.22f * c->speed / (HELI_SPEED * smul)), v3_scale(side, 0.15f * steer))));
        c->up = v3_norm(v3_add(v3_scale(c->up, 0.92f), v3_scale(want_up, 0.08f)));
        c->air_time += dt;
    }
    c->ground_vy = 0;
}

void heli_draw(const HeliModels *h, const Mat4 *cm, f32 spin) {
    if (h->frame) r_draw_model(h->frame, cm);
    if (h->blades) {
        Mat4 t = m4_translate(v3(0, ROTOR_Y, 0)), r = m4_rot_y(spin), tr = m4_mul(&t, &r), m = m4_mul(cm, &tr);
        r_draw_model(h->blades, &m);
    }
    if (h->tail) {
        f32 c = cosf(spin * 1.7f), s = sinf(spin * 1.7f);
        Mat4 rz = {{c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, -11.9f, 4.2f, 0.6f, 1}}; /* about the side axis, beside the fin */
        Mat4 m = m4_mul(cm, &rz);
        r_draw_model(h->tail, &m);
    }
}

/* the rotor: 11 blade thumps in one loop (22000 samples at 22050 Hz = exactly 11 periods of 2000 -> no click at the seam):
 * each thump = a low sine knock (75 Hz falling to 55) + a little dull noise, both fading fast; under it a low hum */
const void *heli_sound(Arena *a) {
    enum { PERIOD = 2000, BEATS = 11, N = PERIOD * BEATS };
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    u32 r = 12345;
    f32 lp = 0;
    for (int i = 0; i < N; i++) {
        int k = i % PERIOD;
        f32 t = (f32)k / 22050.0f, env = expf(-t / 0.022f);
        f32 ph = 6.2831853f * (55.0f * t + 20.0f * 0.02f * (1.0f - expf(-t / 0.02f)));
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f;
        lp += (nz - lp) * 0.08f; /* dull (low-passed) noise */
        f32 hum = 0.10f * sinf(6.2831853f * 45.0f * (f32)i / 22050.0f) * (0.8f + 0.2f * cosf(6.2831853f * (f32)k / PERIOD));
        f32 v = 0.85f * sinf(ph) * env + 1.4f * lp * env * (k < 600 ? 1.0f : 0.0f) + hum;
        d[i] = (s16)CLAMP(v * 22000.0f, -32000.0f, 32000.0f);
    }
    s->data = d;
    s->n = N;
    s->rate = 22050;
    return s;
}
