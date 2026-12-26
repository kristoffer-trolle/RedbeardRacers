#include "heli.h"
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
        mb_box(&mb, v3(-0.3f, 3.2f, -0.3f), v3(0.3f, ROTOR_Y, 0.3f), 0x6a6a6a);               /* mast */
        mb_box(&mb, v3(-12.0f, 2.4f, -0.45f), v3(-3.0f, 3.2f, 0.45f), 0xF4F4F4);             /* tail boom */
        mb_box(&mb, v3(-9.0f, 2.45f, -0.5f), v3(-6.0f, 3.15f, 0.5f), 0xC91A09);              /* red band */
        mb_box(&mb, v3(-12.6f, 2.0f, -0.25f), v3(-11.2f, 5.6f, 0.25f), 0xC91A09);            /* fin */
        mb_box(&mb, v3(-4.0f, 2.2f, -0.6f), v3(-2.6f, 3.4f, 0.6f), 0x9a9a9a);                /* boom mount */
        h->frame = mb_finish(&mb, "heli frame");
    }
    if (mb_begin(&mb, a, 12.0f)) {
        mb_box(&mb, v3(-0.8f, -0.2f, -0.8f), v3(0.8f, 0.45f, 0.8f), 0xC91A09);               /* hub */
        mb_box(&mb, v3(-10.0f, 0.0f, -0.5f), v3(10.0f, 0.2f, 0.5f), 0x1b1b1b);               /* blades */
        mb_box(&mb, v3(-0.5f, 0.0f, -10.0f), v3(0.5f, 0.2f, 10.0f), 0x1b1b1b);
        for (int k = 0; k < 4; k++) { /* yellow tips */
            f32 sx = k == 0 ? 1 : k == 1 ? -1 : 0, sz = k == 2 ? 1 : k == 3 ? -1 : 0;
            mb_box(&mb, v3(sx * 8.8f - (sz ? 0.55f : 0.0f) - (sx < 0 ? 1.2f : 0), 0.02f, sz * 8.8f - (sx ? 0.55f : 0.0f) - (sz < 0 ? 1.2f : 0)),
                   v3(sx * 8.8f + (sz ? 0.55f : 0.0f) + (sx > 0 ? 1.2f : 0), 0.22f, sz * 8.8f + (sx ? 0.55f : 0.0f) + (sz > 0 ? 1.2f : 0)), 0xF2CD37);
        }
        h->blades = mb_finish(&mb, "heli rotor");
    }
    if (mb_begin(&mb, a, 3.0f)) { /* tail rotor: in the x-y plane, turns about z */
        mb_box(&mb, v3(-2.0f, -0.25f, -0.1f), v3(2.0f, 0.25f, 0.1f), 0x1b1b1b);
        mb_box(&mb, v3(-0.25f, -2.0f, -0.1f), v3(0.25f, 2.0f, 0.1f), 0x1b1b1b);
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
