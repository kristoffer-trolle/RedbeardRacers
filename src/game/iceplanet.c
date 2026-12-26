/* The Ice Planet's game side - see iceplanet.h. */
#include <stdlib.h>
#include "iceplanet.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../render/render.h"
#include "atmos.h"

#include <string.h>

#define SNOW_B 56.0f  /* the snow box: flakes in a cube this big, drawn 2x2x2 round the eye, blown along by the wind */
#define SNOW_N 600
#define VEIL_LV 6     /* the storm's veil over the starry sky: alpha steps */
#define SNOW_PARTS 4 /* (14-12: the flakes in 4 equal shares - fewer drawn towards the planet's edge = the snow thins out) */
static Model *g_snow[SNOW_PARTS], *g_veil[VEIL_LV], *g_oglow; /* (g_oglow: round 55h, the orange crystals' glow) */
static const Sound *g_wind;
static int g_wind_ch = -1;
static const Vec3 k_wind = {13.0f, -7.5f, 5.0f}; /* (units/s: sideways and down) */

/* the storm's howl: low noise in slow gusts and a thin whistle, a seamless 4 s loop (everything periodic in it) */
static const Sound *storm_sound(Arena *a) {
    enum { RATE = 16000, N = RATE * 4 };
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    f32 *nz = (f32 *)malloc(sizeof(f32) * N); /* (round 68: heap, once - 256 KB of BSS before) */
    if (!nz) return NULL;
    u32 r = 99u;
    for (int i = 0; i < N; i++) { r = r * 1664525u + 1013904223u; nz[i] = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f; }
    f32 lp = 0, lp2 = 0, hp = 0;
    for (int pass = 0; pass < 2; pass++) /* (twice round: the filters' state is settled when the loop starts) */
        for (int i = 0; i < N; i++) {
            f32 t = (f32)i / N;
            f32 gust = 0.55f + 0.3f * sinf(6.2831853f * t) + 0.15f * sinf(6.2831853f * 3.0f * t + 1.3f);
            f32 k = 0.02f + 0.05f * gust; /* (the gusts open the filter: the howl rises) */
            lp += (nz[i] - lp) * k;
            lp2 += (lp - lp2) * k;
            hp += (nz[i] - hp) * 0.35f;
            f32 whistle = 0.06f * sinf(6.2831853f * (700.0f * 4.0f + 40.0f * sinf(6.2831853f * 2.0f * t)) * t) * gust * gust;
            f32 v = 5.0f * lp2 * gust + 0.08f * (nz[i] - hp) * gust + whistle;
            if (pass) d[i] = (s16)CLAMP(v * 15000.0f, -32000.0f, 32000.0f);
        }
    free(nz);
    s->data = d;
    s->n = N;
    s->rate = RATE;
    return s;
}

void iceplanet_init(Arena *a) {
    g_wind_ch = -1;
    g_wind = storm_sound(a);
    MeshBuilder mb;
    u32 r = 777u;
    for (int sp = 0; sp < SNOW_PARTS; sp++)
    if (mb_begin(&mb, a, SNOW_B + 2.0f)) { /* the flakes: short streaks along the wind, two crossed planes each */
        mb.alpha_rgb = 1;
        Vec3 w = v3_norm(k_wind), a1 = v3_norm(v3_cross(w, v3(0, 1, 0))), a2 = v3_norm(v3_cross(w, a1));
        for (int i = 0; i < SNOW_N / SNOW_PARTS; i++) {
            f32 p[3];
            for (int k = 0; k < 3; k++) { r = r * 1664525u + 1013904223u; p[k] = (f32)(r >> 8) / 16777216.0f * SNOW_B; }
            r = r * 1664525u + 1013904223u;
            f32 len = 0.25f + (f32)(r >> 24) / 255.0f * 0.45f, wd = 0.07f + (f32)((r >> 16) & 255) / 255.0f * 0.06f;
            Vec3 c = v3(p[0], p[1], p[2]), h = v3_scale(w, len);
            for (int pl = 0; pl < 2; pl++) {
                Vec3 ax = v3_scale(pl ? a2 : a1, wd);
                Vec3 q[4] = {v3_sub(v3_sub(c, h), ax), v3_add(v3_sub(c, h), ax), v3_add(v3_add(c, h), ax), v3_sub(v3_add(c, h), ax)};
                f32 uv[8] = {0};
                u32 col[4] = {0x50FFFFFF, 0x50FFFFFF, 0xE0FFFFFF, 0xE0FFFFFF};
                mb_quad4(&mb, q, uv, col);
                Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                u32 col2[4] = {col[0], col[3], col[2], col[1]};
                mb_quad4(&mb, q2, uv, col2);
            }
        }
        g_snow[sp] = mb_finish(&mb, "snow storm");
    }
    for (int lv = 0; lv < VEIL_LV; lv++) { /* the veil: a sphere in the storm's colour, see-through by steps */
        if (!mb_begin(&mb, a, 1.2f)) break;
        mb.alpha_rgb = 1;
        u32 al = (u32)(255.0f * (lv + 1) / VEIL_LV) << 24;
        enum { SG = 16, RG = 8 };
        for (int i = 0; i < RG; i++)
            for (int j = 0; j < SG; j++) {
                Vec3 q[4];
                for (int k = 0; k < 4; k++) {
                    int ii = i + (k == 1 || k == 2), jj = j + (k >= 2);
                    f32 e = -1.5707963f + 3.1415927f * ii / RG, az = 6.2831853f * jj / SG;
                    q[k] = v3(cosf(e) * cosf(az), sinf(e), cosf(e) * sinf(az));
                }
                f32 uv[8] = {0};
                u32 c[4] = {al | ICE_STORM_RGB, al | ICE_STORM_RGB, al | ICE_STORM_RGB, al | ICE_STORM_RGB};
                mb_quad4(&mb, q, uv, c);
                Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                mb_quad4(&mb, q2, uv, c);
            }
        g_veil[lv] = mb_finish(&mb, "storm veil");
    }
    if (mb_begin(&mb, a, 1.2f)) { /* round 55h: a soft orange glow disc (a billboard) for the crystals in the dome */
        mb.alpha_rgb = 1;
        enum { GS = 20 };
        for (int k = 0; k < GS; k++) {
            f32 a0 = 6.2831853f * k / GS, a1 = 6.2831853f * (k + 1) / GS;
            for (int ring = 0; ring < 2; ring++) {
                f32 r0 = ring ? 0.35f : 0.0f, r1 = ring ? 1.0f : 0.35f;
                u32 c0 = ring ? 0x88FF8A1Au : 0xD0FFB040u, c1 = ring ? 0x00FF6A00u : 0x88FF8A1Au;
                Vec3 q[4] = {v3(cosf(a0) * r0, sinf(a0) * r0, 0), v3(cosf(a0) * r1, sinf(a0) * r1, 0), v3(cosf(a1) * r1, sinf(a1) * r1, 0), v3(cosf(a1) * r0, sinf(a1) * r0, 0)};
                f32 uv[8] = {0};
                u32 c[4] = {c0, c1, c1, c0};
                mb_quad4(&mb, q, uv, c);
                Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                u32 cc2[4] = {c0, c0, c1, c1};
                mb_quad4(&mb, q2, uv, cc2);
            }
        }
        g_oglow = mb_finish(&mb, "orange glow");
    }
}

f32 iceplanet_storm(const World *w, Vec3 eye) {
    if (!w->planet_m) return 0;
    f32 dx = eye.x - w->planet_c.x, dz = eye.z - w->planet_c.z, dh = sqrtf(dx * dx + dz * dz), dy = eye.y - w->planet_c.y;
    f32 k = CLAMP((w->planet_r + 110.0f - dh) / 80.0f, 0.0f, 1.0f) * CLAMP((170.0f - dy) / 80.0f, 0.0f, 1.0f) * CLAMP((dy + 40.0f) / 30.0f, 0.0f, 1.0f);
    return k * k * (3.0f - 2.0f * k);
}

void iceplanet_draw_veil(Vec3 eye, f32 radius, f32 k) {
    int lv = (int)(k * VEIL_LV + 0.5f) - 1;
    if (lv < 0 || !g_veil[lv]) return;
    Mat4 m = {{radius, 0, 0, 0, 0, radius, 0, 0, 0, 0, radius, 0, eye.x, eye.y, eye.z, 1}};
    r_fog(0);
    r_depth_write(0);
    r_draw_model(g_veil[lv], &m);
    r_depth_write(1);
    r_fog(1);
}

static int sheltered(const World *w, Vec3 eye) { /* in the dome or the cave: no snow, the storm muffled */
    Vec3 d = v3_sub(eye, w->dome_c);
    if (w->dome_r > 0 && d.x * d.x + d.z * d.z < w->dome_r * w->dome_r * 0.7f && d.y < 50.0f) return 1;
    d = v3_sub(eye, w->ip_cave);
    return w->ip_cave.y != 0 && d.x * d.x + d.z * d.z < 26.0f * 26.0f && d.y < 14.0f;
}

void iceplanet_draw_snow(const Play *p, f32 k) {
    if (!g_snow[0] || k < 0.25f || sheltered(p->w, p->eye)) return;
    Vec3 e = p->eye;
    { /* 14-12: snow only over the planet's surface, thinning out towards its edge (the storm's haze reaches further) */
        const World *w = p->w;
        f32 dx = e.x - w->planet_c.x, dz = e.z - w->planet_c.z, dh = sqrtf(dx * dx + dz * dz), dy = e.y - w->planet_c.y;
        k *= CLAMP((w->planet_r - 10.0f - dh) / 90.0f, 0.0f, 1.0f) * CLAMP((dy + 6.0f) / 10.0f, 0.0f, 1.0f); /* (thinning over the last 90) */
    }
    int parts = (int)(k * SNOW_PARTS + 0.5f);
    if (parts <= 0) return;
    f32 t = (f32)p->now;
    f32 o[3] = {fmodf(k_wind.x * t, SNOW_B), fmodf(k_wind.y * t, SNOW_B), fmodf(k_wind.z * t, SNOW_B)}, ev[3] = {e.x, e.y, e.z}, b[3];
    int lo[3];
    for (int a = 0; a < 3; a++) { /* the box holding the eye, and which neighbour is nearer */
        b[a] = floorf((ev[a] - o[a]) / SNOW_B) * SNOW_B + o[a];
        lo[a] = ev[a] - b[a] < SNOW_B * 0.5f ? -1 : 0;
    }
    r_depth_write(0);
    for (int i = 0; i < 8; i++) {
        Mat4 m = m4_translate(v3(b[0] + (lo[0] + (i & 1)) * SNOW_B, b[1] + (lo[1] + ((i >> 1) & 1)) * SNOW_B, b[2] + (lo[2] + (i >> 2)) * SNOW_B));
        for (int sp = 0; sp < parts && sp < SNOW_PARTS; sp++) if (g_snow[sp]) r_draw_model(g_snow[sp], &m);
    }
    r_depth_write(1);
}

void iceplanet_sound(const Play *p, f32 k) {
    if (!g_wind) return;
    f32 vol = k * (sheltered(p->w, p->eye) ? 0.25f : 0.7f) * (p->pl->in_car ? 0.6f : 1.0f);
    if (vol < 0.01f) {
        if (g_wind_ch >= 0) snd_stop(g_wind_ch);
        g_wind_ch = -1;
        return;
    }
    if (g_wind_ch < 0 || !snd_playing(g_wind_ch)) g_wind_ch = snd_play(g_wind, vol, 1.0f, 0, 1);
    else snd_set(g_wind_ch, vol, 1.0f, 0);
}

void iceplanet_draw_dome(const Play *p) {
    const World *w = p->w;
    if (!w->dome_m || world_planet_hides(w, p->eye, w->dome_c)) return;
    Vec3 d = v3_sub(w->dome_c, p->eye);
    if (v3_dot(d, d) > 700.0f * 700.0f) return;
    Mat4 m = m4_translate(w->dome_c);
    r_depth_write(0); /* (see-through: what is inside and behind still shows) */
    if (g_oglow && w->dome_glow.y != 0) { /* round 55h: the orange crystals glow (pulsing slowly) - a billboard facing the eye */
        Vec3 f = v3_sub(p->eye, w->dome_glow);
        f.y = 0;
        if (v3_len(f) > 0.01f) {
            f = v3_norm(f);
            Vec3 u = v3(-f.z, 0, f.x), v = v3(0, 1, 0);
            f32 r = 7.0f + 1.0f * sinf((f32)p->now * 2.2f);
            Mat4 g = {{u.x * r, u.y * r, u.z * r, 0, v.x * r, v.y * r, v.z * r, 0, f.x, f.y, f.z, 0, w->dome_glow.x, w->dome_glow.y, w->dome_glow.z, 1}};
            r_draw_model(g_oglow, &g);
        }
    }
    r_draw_model(w->dome_m, &m);
    if (iceplanet_storm(w, p->eye) > 0.5f && !sheltered(w, p->eye)) { /* round 58f: in the storm the dome shines through it (drawn again without fog - additive was far too bright) */
        r_fog(0);
        r_draw_model(w->dome_m, &m);
        r_fog(1);
    }
    /* (round 58: the antennas' glow dots are gone again) */
    /* round 58f: the orange glow: an aura round the dome and a glowing column along each antenna rod -
     * additive, through the storm (atmos_oglow_flush after the screen tint) */
    f32 pulse = 0.85f + 0.15f * sinf((f32)p->now * 1.7f);
    if (!sheltered(w, p->eye)) atmos_oglow(v3_add(w->dome_c, v3(0, 18.0f, 0)), 72.0f, 0.5f * pulse, 650.0f);
    for (int k = 0; k < w->nant && k < 4; k++)
        atmos_oglow_line(v3_sub(w->ant_tip[k], v3(0, 17.6f, 0)), v3_add(w->ant_tip[k], v3(0, 0.6f, 0)), 1.5f, 0.9f * pulse, 420.0f);
    r_depth_write(1);
}

/* round 59: the Blacktron base's see-through neon shields (drawn like the dome: last, no depth writing) and its green glow */
void iceplanet_draw_btbase(const Play *p) {
    const World *w = p->w;
    if (!w->bt_shield_m || world_planet_hides(w, p->eye, w->bt_c)) return;
    Vec3 d = v3_sub(w->bt_c, p->eye);
    if (v3_dot(d, d) > 700.0f * 700.0f) return;
    r_depth_write(0);
    r_draw_model(w->bt_shield_m, &w->bt_xf);
    int storm = iceplanet_storm(w, p->eye) > 0.5f && !sheltered(w, p->eye);
    if (storm) { /* (in the storm they shine through it, as the dome) */
        r_fog(0);
        r_draw_model(w->bt_shield_m, &w->bt_xf);
        r_fog(1);
    }
    r_depth_write(1);
    f32 pulse = 0.85f + 0.15f * sinf((f32)p->now * 2.3f);
    for (int k = 0; k < 2; k++) {
        atmos_gglow(w->bt_glow[k], 17.0f, 0.4f * pulse, 520.0f);
        atmos_gglow_line(v3_sub(w->bt_ant[k], v3(0, 20.4f, 0)), v3_add(w->bt_ant[k], v3(0, 0.6f, 0)), 1.5f, 0.9f * pulse, 420.0f);
    }
}
