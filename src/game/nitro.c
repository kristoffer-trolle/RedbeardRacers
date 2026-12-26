#include "nitro.h"
#include "../audio/audio.h"
#include "../render/render.h"
#include <math.h>

/* a jet's roar: low-passed noise (two filters: a rushing hiss and a deep rumble) + a growling saw at 70 Hz that wobbles;
 * 1 s, the ends cross-faded into each other so it loops without a click */
const void *nitro_sound(Arena *a) {
    enum { RATE = 22050, N = 22048, FADE = 2000 }; /* (N: a multiple of 16 - Wii loops are cut to 32 bytes) */
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    f32 *t = arena_alloc(a, (N + FADE) * sizeof(f32), 8);
    if (!s || !d || !t) return NULL;
    u32 r = 777;
    f32 lp1 = 0, lp2 = 0, ph = 0;
    for (int i = 0; i < N + FADE; i++) {
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f;
        lp1 += (nz - lp1) * 0.35f;  /* hiss */
        lp2 += (nz - lp2) * 0.025f; /* rumble */
        f32 f = 70.0f + 6.0f * sinf(6.2831853f * 3.0f * (f32)i / RATE);
        ph += f / RATE;
        ph -= floorf(ph);
        f32 saw = ph * 2.0f - 1.0f;
        t[i] = 0.32f * lp1 + 2.2f * lp2 + 0.22f * saw;
    }
    for (int i = 0; i < N; i++) {
        f32 v = t[i];
        if (i < FADE) { f32 k = (f32)i / FADE; v = v * k + t[N + i] * (1.0f - k); } /* (the loop's seam) */
        d[i] = (s16)CLAMP(v * 20000.0f, -32000.0f, 32000.0f);
    }
    s->data = d;
    s->n = N;
    s->rate = RATE;
    return s;
}

/* speed streaks: thin white dashes rushing out from the middle - drawn as dotted rays (r_quad2d is axis-aligned), each ray
 * moves out over a few frames and starts again somewhere else; the more speed, the more and the brighter */
void nitro_streaks(int sw, int sh, f32 k, u32 frame) {
    if (k <= 0.01f) return;
    k = MIN(k, 1.0f);
    int n = 8 + (int)(28 * k);
    f32 cx = sw * 0.5f, cy = sh * 0.46f, R = sqrtf(cx * cx + cy * cy), px = MAX(2.0f, sh / 240.0f * 2.2f);
    for (int i = 0; i < n; i++) {
        u32 h = (u32)i * 2654435761u;
        f32 life = (f32)((frame + (h >> 8) % 23) % 23) / 23.0f; /* 0..1: out along its ray */
        u32 seed = (u32)i * 7919u + (frame + (h >> 8) % 23) / 23 * 104729u;
        seed ^= seed >> 13, seed *= 2246822519u, seed ^= seed >> 16;
        f32 an = (f32)(seed & 1023) / 1024.0f * 6.2831853f, ca = cosf(an), sa = sinf(an);
        f32 r0 = R * (0.35f + 0.65f * life), len = R * (0.12f + 0.25f * k);
        int dots = 10;
        for (int j = 0; j < dots; j++) {
            f32 rr = r0 + len * (f32)j / dots;
            f32 x = cx + ca * rr, y = cy + sa * rr;
            if (x < -px || y < -px || x > sw || y > sh) break;
            u32 al = (u32)(230.0f * k * (1.0f - (f32)j / dots) * (0.3f + 0.7f * life));
            r_quad2d(x - px * 0.5f, y - px * 0.5f, px, px, 0, 0, 0, 0, 0, 0xffffff00u | MIN(al, 255u));
        }
    }
    /* the edges a little darker and blurred-looking: a soft frame */
    u32 ea = (u32)(70.0f * k);
    f32 b = sh * 0.06f;
    r_quad2d(0, 0, (f32)sw, b, 0, 0, 0, 0, 0, 0x00000000u | ea);
    r_quad2d(0, sh - b, (f32)sw, b, 0, 0, 0, 0, 0, 0x00000000u | ea);
    r_quad2d(0, b, b, sh - 2 * b, 0, 0, 0, 0, 0, 0x00000000u | ea);
    r_quad2d(sw - b, b, b, sh - 2 * b, 0, 0, 0, 0, 0, 0x00000000u | ea);
}
