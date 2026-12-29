#include "atmos.h"

#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "../platform/platform.h"

f32 g_atmos_sun_k = 1.0f, g_atmos_cloud, g_atmos_cloud_rot;
int g_atmos_sky_kind;
static Model *g_sky_kind[3]; /* 22-12: [1] the tropical sky (deep blue over a turquoise horizon), [2] the overcast one (grey) */
#define CLOUD_LV 4
static Model *g_cloud[CLOUD_LV]; /* 22-12: the cloud dome at CLOUD_LV opacities (no per-draw colour on the Wii) */
static Model *g_moon_halo, *g_moonpath;
static Model *g_sky, *g_sun, *g_moon, *g_shadow, *g_glow, *g_pool, *g_glow_g, *g_pool_g, *g_glow_b;
static Model *g_beam; /* the headlight beam (atmos_pool_dir) */
/* 14-12: his own car's headlights = ONE long cone lying on the ground: BEAM_R rows along x 0..1 by BEAM_C columns across z -1..1,
 * every vertex its own "bone" so atmos_beam can lay it on the ground point by point (r_draw_skinned) */
#define BEAM_R 12
#define BEAM_C 5
static Model *g_cone;
#define SPACE_LV 8
static Model *g_space[SPACE_LV]; /* round 54: the starry night dome over the Ice Planet, at SPACE_LV opacities (atmos_sky's `space`) */
static void draw_billboard(const Model *m, Vec3 c, Vec3 dir_to_cam, f32 r);
Vec3 g_atmos_eye; /* set by the game each frame (glows face the camera) */
#define OG_LV 4
#define OG_COL 6
#define OG_MAX 48
static Model *g_og_disc[OG_COL][OG_LV], *g_og_strip[OG_COL][OG_LV]; /* [0 orange, 1 neon green (round 59: Blacktron), 2 red (16-12: Shadow Redbeard), 3 yellow (19-12: the chief), 4 white (Governor Broadside), 5 blue (the king)] */
static Model *g_pool_r; /* 16-12: Shadow Redbeard's red light on the ground (additive, after the tint) */
static struct { Vec3 a, b; f32 size; int lv, line, col; } g_og[OG_MAX];
static int g_nog;

/* the sun used for the blob-shadow offset (fixed: the terrain light is baked) */
static const f32 SUN[3] = {0.5f, 0.62f, 0.45f};

static u32 lerp_rgb(u32 a, u32 b, f32 t) {
    t = CLAMP(t, 0.0f, 1.0f);
    u32 r = 0;
    for (int s = 0; s < 32; s += 8) {
        f32 ca = (f32)((a >> s) & 255), cb = (f32)((b >> s) & 255);
        r |= (u32)(ca + (cb - ca) * t) << s;
    }
    return r;
}

/* disc in the xy plane facing +z, centre colour cin, rim cout (0xAARRGGBB), radius 1 */
static void disc(MeshBuilder *mb, u32 cin, u32 cout, int seg) {
    for (int k = 0; k < seg; k++) {
        f32 a0 = 6.2831853f * k / seg, a1 = 6.2831853f * (k + 1) / seg;
        Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0), sinf(a0), 0), v3(cosf(a1), sinf(a1), 0), v3(0, 0, 0)};
        u32 c[4] = {cin, cout, cout, cin};
        f32 uv[8] = {0};
        mb_quad4(mb, p, uv, c);
    }
}

f32 g_atmos_dusk_now, g_atmos_sky_a = 1.0f, g_atmos_rain, g_atmos_storm, g_atmos_dusk_k = 1.0f;
static Model *g_dusk[2], *g_grey[2];
#define RAIN_SKY 0xa4aeb8
#define STORM_SKY 0x7a8490
/* (the colours before the screen's warm tint - k_dusk_tint - is multiplied on: horizon, a little up, the top; the horizon by the sun) */
static const struct { u32 lo, mid, hi, sun, tint; } k_dusk[2] = {
    {0xe08a3c, 0xf8c048, 0xfff060, 0xfff490, 0xf6b468},  /* deep orange haze, golden above */
    {0xf6d468, 0xd2f884, 0x84ffe0, 0xfff49a, 0xf0d890}}; /* gold, yellow-green, turquoise on top */
static f32 smooth(f32 a, f32 b, f32 x) { x = CLAMP((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
f32 atmos_dusk(f32 tod, int *kind) {
    f32 day = floorf(tod), t = tod - day;
    *kind = ((int)day + (t > 0.5f)) & 1 ? 0 : 1;
    return g_atmos_dusk_k * (t < 0.5f ? smooth(0.232f, 0.262f, t) * (1.0f - smooth(0.295f, 0.33f, t)) : smooth(0.60f, 0.68f, t) * (1.0f - smooth(0.75f, 0.79f, t)));
}
static f32 dusk_sun(f32 caz) { f32 s = 0.5f + 0.5f * caz; return s * s * s; } /* (how much of the sun's side: cos of the angle to it) */

void atmos_init(Arena *a) {
    MeshBuilder mb;
    /* unit dome (scaled when drawn): rings from below the horizon up to the zenith */
    enum { SEG = 24, RING = 8 };
    static const f32 el[RING + 1] = {-0.35f, -0.02f, 0.04f, 0.1f, 0.2f, 0.35f, 0.55f, 0.8f, 1.5707f};
    static const u32 k_lo[3] = {ATMOS_HAZE, 0x9ee4f2, 0xb4bcc4}, k_hi[3] = {0x4f8fdc, 0x1a66d8, 0x8e9aa8};
    for (int kind = 0; kind < 3; kind++) {
    mb_begin(&mb, a, 1.2f);
    for (int r = 0; r < RING; r++)
        for (int k = 0; k < SEG; k++) {
            Vec3 p[4];
            u32 c[4];
            f32 uv[8] = {0};
            for (int q = 0; q < 4; q++) {
                int rr = r + (q == 1 || q == 2), kk = k + (q >= 2);
                f32 e = el[rr], az = 6.2831853f * kk / SEG;
                p[q] = v3(cosf(e) * cosf(az), sinf(e), cosf(e) * sinf(az));
                f32 up = CLAMP(e / 1.2f, 0.0f, 1.0f);
                c[q] = e < 0 ? k_lo[kind] : lerp_rgb(k_lo[kind], k_hi[kind], sqrtf(up)); /* haze -> deep blue */
            }
            mb_quad4(&mb, p, uv, c);
        }
    g_sky_kind[kind] = mb_finish(&mb, kind == 2 ? "overcast sky" : kind ? "tropical sky" : "sky");
    }
    g_sky = g_sky_kind[0];
    for (int kind = 0; kind < 4; kind++) { /* sunrise / sunset (0, 1: +x = towards the sun), rain (2) and storm (3): faded in over the sky */
        if (!mb_begin(&mb, a, 1.2f)) break;
        mb.alpha_rgb = 1;
        for (int r = 0; r < RING; r++)
            for (int k = 0; k < SEG; k++) {
                Vec3 p[4];
                u32 c[4];
                f32 uv[8] = {0};
                for (int q = 0; q < 4; q++) {
                    int rr = r + (q == 1 || q == 2), kk = k + (q >= 2);
                    f32 e = el[rr], az = 6.2831853f * kk / SEG;
                    p[q] = v3(cosf(e) * cosf(az), sinf(e), cosf(e) * sinf(az));
                    e = MAX(e, 0.0f);
                    if (kind < 2) {
                        c[q] = e < 0.3f ? lerp_rgb(k_dusk[kind].lo, k_dusk[kind].mid, e / 0.3f) : lerp_rgb(k_dusk[kind].mid, k_dusk[kind].hi, CLAMP((e - 0.3f) / 0.45f, 0.0f, 1.0f));
                        c[q] = lerp_rgb(c[q], k_dusk[kind].sun, dusk_sun(cosf(az)) * CLAMP(1.0f - e * 1.1f, 0.0f, 1.0f));
                    } else c[q] = lerp_rgb(kind == 2 ? RAIN_SKY : STORM_SKY, kind == 2 ? 0x8a949e : 0x4c545e, CLAMP((e - 0.25f) / 0.8f, 0.0f, 1.0f));
                    c[q] |= 0xff000000u;
                }
                mb_quad4(&mb, p, uv, c);
            }
        *(kind < 2 ? &g_dusk[kind] : &g_grey[kind - 2]) = mb_finish(&mb, kind < 2 ? "dusk sky" : "rain sky");
    }
    for (int lv = 0; lv < SPACE_LV; lv++) { /* the starry dome: dark blue at the horizon, black at the top, stars */
        f32 al = (f32)(lv + 1) / SPACE_LV;
        if (!mb_begin(&mb, a, 1.2f)) break;
        mb.alpha_rgb = 1;
        enum { SSEG = 40, SRING = 14 };
        for (int r = 0; r < SRING; r++)
            for (int k = 0; k < SSEG; k++) {
                Vec3 p[4];
                u32 c[4];
                f32 uv[8] = {0};
                for (int q = 0; q < 4; q++) {
                    int rr = r + (q == 1 || q == 2), kk = k + (q >= 2);
                    f32 e = rr == 0 ? -0.35f : -0.02f + (1.5907f * (f32)(rr - 1) / (SRING - 1)), az = 6.2831853f * kk / SSEG;
                    p[q] = v3(cosf(e) * cosf(az), sinf(e), cosf(e) * sinf(az));
                    u32 rgb = e < 0 ? ATMOS_SPACE : lerp_rgb(ATMOS_SPACE, 0x02030a, sqrtf(CLAMP(e / 1.0f, 0.0f, 1.0f)));
                    c[q] = ((u32)(255.0f * al) << 24) | rgb;
                }
                mb_quad4(&mb, p, uv, c);
            }
        u32 rs = 12345u;
        for (int i = 0; i < 420; i++) { /* stars: small quads a bit inside the dome, facing its centre */
            rs = rs * 1664525u + 1013904223u;
            f32 az = (f32)(rs >> 8) / 16777216.0f * 6.2831853f;
            rs = rs * 1664525u + 1013904223u;
            f32 e = asinf((f32)(rs >> 8) / 16777216.0f * 0.98f) + 0.02f; /* (evenly over the upper half) */
            rs = rs * 1664525u + 1013904223u;
            f32 sz = 0.0016f + (f32)((rs >> 10) & 255) / 255.0f * 0.0026f;
            u32 tw = (rs >> 20) & 3;
            u32 rgb = tw == 0 ? 0xcfe0ff : tw == 1 ? 0xfff4dc : 0xffffff;
            Vec3 f = v3(cosf(e) * cosf(az), sinf(e), cosf(e) * sinf(az));
            Vec3 u = v3_norm(v3_cross(v3(0, 1, 0), f)), v = v3_cross(f, u);
            Vec3 c0 = v3_scale(f, 0.97f);
            Vec3 p[4] = {v3_add(c0, v3_add(v3_scale(u, -sz), v3_scale(v, -sz))), v3_add(c0, v3_add(v3_scale(u, sz), v3_scale(v, -sz))),
                         v3_add(c0, v3_add(v3_scale(u, sz), v3_scale(v, sz))), v3_add(c0, v3_add(v3_scale(u, -sz), v3_scale(v, sz)))};
            u32 ca = ((u32)(255.0f * al * (0.55f + 0.45f * (f32)((rs >> 4) & 15) / 15.0f)) << 24) | rgb;
            u32 c[4] = {ca, ca, ca, ca};
            f32 uv[8] = {0};
            mb_quad4(&mb, p, uv, c);
            Vec3 q[4] = {p[0], p[3], p[2], p[1]};
            mb_quad4(&mb, q, uv, c);
        }
        g_space[lv] = mb_finish(&mb, "starry sky");
    }
    mb_begin(&mb, a, 1.2f); /* sun: soft halo (drawn twice: big halo, small bright core) */
    mb.alpha_rgb = 1;
    disc(&mb, 0xe0fff4d0, 0x00fff0c0, 16);
    g_sun = mb_finish(&mb, "sun");
    mb_begin(&mb, a, 1.2f); /* moon: pale disc */
    mb.alpha_rgb = 1;
    disc(&mb, 0xffe8ecf8, 0xc0d0d8f0, 16);
    g_moon = mb_finish(&mb, "moon");
    mb_begin(&mb, a, 1.2f); /* 22-12: the moon's cold halo */
    mb.alpha_rgb = 1;
    disc(&mb, 0x70b8d0ff, 0x0090b0ff, 20);
    g_moon_halo = mb_finish(&mb, "moon halo");
    for (int lv = 0; lv < CLOUD_LV; lv++) { /* 22-12: clouds - soft puffs in clumps round the dome (the sky's tint makes them grey) */
        f32 al = (f32)(lv + 1) / CLOUD_LV;
        if (!mb_begin(&mb, a, 1.2f)) break;
        mb.alpha_rgb = 1;
        u32 rs = 0xC10D5u;
        for (int c = 0; c < 36; c++) {
            rs = rs * 1664525u + 1013904223u;
            f32 az = (f32)(rs >> 8) / 16777216.0f * 6.2831853f;
            rs = rs * 1664525u + 1013904223u;
            f32 el = 0.10f + (f32)(rs >> 8) / 16777216.0f * 0.45f;
            for (int k = 0; k < 5; k++) { /* a clump: 5 puffs side by side, the middle ones bigger */
                rs = rs * 1664525u + 1013904223u;
                f32 a2 = az + ((f32)k - 2.0f) * 0.07f, e2 = el + ((f32)((rs >> 9) & 255) / 255.0f - 0.5f) * 0.05f;
                f32 r = (0.07f + 0.05f * (f32)((rs >> 17) & 255) / 255.0f) * (k == 2 ? 1.4f : k == 1 || k == 3 ? 1.15f : 0.85f);
                Vec3 f = v3(cosf(e2) * cosf(a2), sinf(e2), cosf(e2) * sinf(a2)), u = v3_norm(v3_cross(v3(0, 1, 0), f)), v = v3_cross(f, u);
                Vec3 c0 = v3_scale(f, 0.92f);
                u32 cin = ((u32)(235.0f * al) << 24) | (k & 1 ? 0xf4f6f8 : 0xe6eaee), cout = 0x00dde2e8;
                for (int q = 0; q < 12; q++) {
                    f32 a0 = 6.2831853f * q / 12, a1 = 6.2831853f * (q + 1) / 12;
                    Vec3 p[4] = {c0, v3_add(c0, v3_add(v3_scale(u, cosf(a0) * r), v3_scale(v, sinf(a0) * r * 0.55f))),
                                 v3_add(c0, v3_add(v3_scale(u, cosf(a1) * r), v3_scale(v, sinf(a1) * r * 0.55f))), c0};
                    u32 cc[4] = {cin, cout, cout, cin};
                    f32 uv[8] = {0};
                    mb_quad4(&mb, p, uv, cc);
                    Vec3 p2[4] = {p[0], p[3], p[2], p[1]};
                    u32 c2[4] = {cin, cin, cout, cout};
                    mb_quad4(&mb, p2, uv, c2);
                }
            }
        }
        g_cloud[lv] = mb_finish(&mb, "clouds");
    }
    if (mb_begin(&mb, a, 1.2f)) { /* 22-12: the moon on the sea - a strip x 0..1 (out to the horizon), z -1..1, glints along it */
        mb.alpha_rgb = 1;
        u32 rs = 0x900Du;
        for (int i = 0; i < 24; i++) {
            f32 x0 = (f32)i / 24, x1 = (f32)(i + 1) / 24;
            for (int j = 0; j < 4; j++) {
                rs = rs * 1664525u + 1013904223u;
                f32 z0 = -1.0f + j * 0.5f, z1 = z0 + 0.5f, edge = (j == 0 || j == 3) ? 0.35f : 1.0f;
                f32 g = 0.45f + 0.55f * (f32)((rs >> 12) & 255) / 255.0f, fade = (1.0f - x0) * edge * g;
                u32 c0 = (u32)(55.0f * fade) << 24 | 0x9ab8e8, c1 = (u32)(55.0f * (1.0f - x1) * edge * g) << 24 | 0x9ab8e8;
                Vec3 p[4] = {v3(x0, 0, z0 * (0.3f + x0)), v3(x0, 0, z1 * (0.3f + x0)), v3(x1, 0, z1 * (0.3f + x1)), v3(x1, 0, z0 * (0.3f + x1))};
                u32 cc[4] = {c0, c0, c1, c1};
                f32 uv[8] = {0};
                mb_quad4(&mb, p, uv, cc);
            }
        }
        g_moonpath = mb_finish(&mb, "moon path");
    }
    mb_begin(&mb, a, 1.2f); /* lamp glow: a bright core fading out, drawn as a camera-facing disc */
    mb.alpha_rgb = 1;
    disc(&mb, 0xf0fff4c0, 0x00ffd070, 14);
    g_glow = mb_finish(&mb, "glow");
    mb_begin(&mb, a, 1.2f); /* the space base's green light */
    mb.alpha_rgb = 1;
    disc(&mb, 0xf0d8ffd8, 0x0040ff70, 14);
    g_glow_g = mb_finish(&mb, "green glow");
    mb_begin(&mb, a, 1.2f); /* the police car's and the ambulance's blue lamps */
    mb.alpha_rgb = 1;
    disc(&mb, 0xff5a9cff, 0x000a3cff, 14);
    g_glow_b = mb_finish(&mb, "blue glow");

    /* blob shadow: unit disc, dark in the middle, fading out at the rim */
    mb_begin(&mb, a, 1.2f);
    mb.alpha_rgb = 1;
    for (int k = 0; k < 16; k++) {
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        for (int ring = 0; ring < 2; ring++) {
            f32 r0 = ring ? 0.55f : 0.0f, r1 = ring ? 1.0f : 0.55f;
            u32 c0 = 0x90101418, c1 = ring ? 0x00101418 : 0x90101418;
            Vec3 p[4] = {v3(cosf(a0) * r0, 0, sinf(a0) * r0), v3(cosf(a0) * r1, 0, sinf(a0) * r1),
                         v3(cosf(a1) * r1, 0, sinf(a1) * r1), v3(cosf(a1) * r0, 0, sinf(a1) * r0)};
            u32 c[4] = {c0, c1, c1, c0};
            f32 uv[8] = {0};
            mb_quad4(&mb, p, uv, c);
        }
    }
    g_shadow = mb_finish(&mb, "shadow");
    mb_begin(&mb, a, 1.2f); /* pool of lamp light on the ground */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 16; k++) {
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(0, 0, 0)};
        u32 c[4] = {0x60ffd890, 0x00ffd890, 0x00ffd890, 0x60ffd890};
        f32 uv[8] = {0};
        mb_quad4(&mb, p, uv, c);
    }
    g_pool = mb_finish(&mb, "light pool");
    mb_begin(&mb, a, 1.2f); /* headlight beam: the same disc, whiter and much stronger in the middle */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 16; k++) {
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(0, 0, 0)};
        u32 c[4] = {0xb8fff4d8, 0x00fff0c8, 0x00fff0c8, 0xb8fff4d8};
        f32 uv[8] = {0};
        mb_quad4(&mb, p, uv, c);
    }
    g_beam = mb_finish(&mb, "headlight beam");
    mb_begin(&mb, a, 1.2f); /* the cone: bright near the car, fading out with distance and towards the sides */
    mb.alpha_rgb = 1;
    for (int r = 0; r + 1 < BEAM_R; r++)
        for (int c = 0; c + 1 < BEAM_C; c++) {
            static const f32 k_ca[BEAM_C] = {0.0f, 0.7f, 1.0f, 0.7f, 0.0f};
            Vec3 p[4];
            u32 col[4];
            f32 uv[8] = {0};
            for (int q = 0; q < 4; q++) {
                int rr = r + (q == 1 || q == 2), cc = c + (q >= 2);
                f32 t = (f32)rr / (BEAM_R - 1), in = rr == 0 ? 0.35f : rr == 1 ? 0.85f : 1.0f;
                f32 al = in * powf(1.0f - t, 1.2f) * k_ca[cc];
                p[q] = v3(t, 0, -1.0f + 2.0f * cc / (BEAM_C - 1));
                col[q] = (u32)(al * 255.0f) << 24 | 0xfff0cc;
            }
            mb_quad4(&mb, p, uv, col);
        }
    g_cone = mb_finish(&mb, "headlight cone");
    if (g_cone) { /* each vertex: its bone = its grid point */
        BrmVert *v = (BrmVert *)g_cone->verts;
        f32 ps = 1.0f / (f32)(1 << g_cone->h->pos_frac);
        for (u32 i = 0; i < g_cone->h->nverts; i++) {
            int r = (int)floorf(v[i].pos[0] * ps * (BEAM_R - 1) + 0.5f), c = (int)floorf((v[i].pos[2] * ps + 1.0f) * 0.5f * (BEAM_C - 1) + 0.5f);
            v[i].bone = (u16)(CLAMP(r, 0, BEAM_R - 1) * BEAM_C + CLAMP(c, 0, BEAM_C - 1));
        }
    }
    mb_begin(&mb, a, 1.2f); /* (green) */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 16; k++) {
        f32 a0 = 6.2831853f * k / 16, a1 = 6.2831853f * (k + 1) / 16;
        Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(0, 0, 0)};
        u32 c[4] = {0x5050ff80, 0x0050ff80, 0x0050ff80, 0x5050ff80};
        f32 uv[8] = {0};
        mb_quad4(&mb, p, uv, c);
    }
    g_pool_g = mb_finish(&mb, "green light pool");
    /* round 58f: the Ice Planet's orange glow (drawn additively, fog off, after the screen tint = it shines through the storm
     * and the dark): a soft disc and a strip (x -1..1, y 0..1) - OG_LV strengths (no per-draw colour on the Wii) */
    for (int col = 0; col < OG_COL; col++)
    for (int lv = 0; lv < OG_LV; lv++) {
        static const u32 k_mid[OG_COL] = {0xFF7A10u, 0x9CFF20u, 0xFF1808u, 0xFFD820u, 0xD8E8FFu, 0x2060FFu}, k_in[OG_COL] = {0xFFA040u, 0xD8FF60u, 0xFF5030u, 0xFFF8A0u, 0xFFFFFFu, 0x70B0FFu}, k_out[OG_COL] = {0x00FF6000u, 0x0060FF00u, 0x00FF0000u, 0x00FFD000u, 0x00B0D0FFu};
        u32 A = (u32)(150.0f * (f32)(lv + 1) / OG_LV);
        u32 mid = (A / 2) << 24 | k_mid[col], in = A << 24 | k_in[col], out = k_out[col];
        mb_begin(&mb, a, 1.2f);
        mb.alpha_rgb = 1;
        for (int k = 0; k < 20; k++) {
            f32 a0 = 6.2831853f * k / 20, a1 = 6.2831853f * (k + 1) / 20;
            static const f32 rr[3] = {0.0f, 0.3f, 1.0f};
            for (int ring = 0; ring < 2; ring++) {
                f32 r0 = rr[ring], r1 = rr[ring + 1];
                u32 c0 = ring ? mid : in, c1 = ring ? out : mid;
                Vec3 q[4] = {v3(cosf(a0) * r0, sinf(a0) * r0, 0), v3(cosf(a0) * r1, sinf(a0) * r1, 0), v3(cosf(a1) * r1, sinf(a1) * r1, 0), v3(cosf(a1) * r0, sinf(a1) * r0, 0)};
                f32 uv[8] = {0};
                u32 c[4] = {c0, c1, c1, c0};
                mb_quad4(&mb, q, uv, c);
                Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                u32 c2[4] = {c0, c0, c1, c1};
                mb_quad4(&mb, q2, uv, c2);
            }
        }
        g_og_disc[col][lv] = mb_finish(&mb, col == 5 ? "blue glow" : col == 4 ? "white glow disc" : col == 3 ? "yellow glow disc" : col == 2 ? "red glow disc" : col ? "green glow disc" : "orange glow disc");
        mb_begin(&mb, a, 1.2f);
        mb.alpha_rgb = 1;
        static const f32 xs[3] = {-1.0f, 0.0f, 1.0f}, ys[4] = {0.0f, 0.12f, 0.88f, 1.0f};
        for (int i = 0; i < 2; i++)
            for (int j = 0; j < 3; j++) {
                u32 cc[2][2]; /* [x][y] */
                for (int u = 0; u < 2; u++)
                    for (int v = 0; v < 2; v++) {
                        int edge = (i + u) != 1 || (j + v) == 0 || (j + v) == 3;
                        cc[u][v] = edge ? out : in;
                    }
                Vec3 q[4] = {v3(xs[i], ys[j], 0), v3(xs[i + 1], ys[j], 0), v3(xs[i + 1], ys[j + 1], 0), v3(xs[i], ys[j + 1], 0)};
                f32 uv[8] = {0};
                u32 c[4] = {cc[0][0], cc[1][0], cc[1][1], cc[0][1]};
                mb_quad4(&mb, q, uv, c);
                Vec3 q2[4] = {q[0], q[3], q[2], q[1]};
                u32 c2[4] = {c[0], c[3], c[2], c[1]};
                mb_quad4(&mb, q2, uv, c2);
            }
        g_og_strip[col][lv] = mb_finish(&mb, col == 5 ? "blue glow" : col == 4 ? "white glow strip" : col == 3 ? "yellow glow strip" : col == 2 ? "red glow strip" : col ? "green glow strip" : "orange glow strip");
    }
    mb_begin(&mb, a, 1.2f); /* (red, on the ground) */
    mb.alpha_rgb = 1;
    for (int k = 0; k < 20; k++) {
        f32 a0 = 6.2831853f * k / 20, a1 = 6.2831853f * (k + 1) / 20;
        Vec3 p[4] = {v3(0, 0, 0), v3(cosf(a0), 0, sinf(a0)), v3(cosf(a1), 0, sinf(a1)), v3(0, 0, 0)};
        u32 c[4] = {0x90ff2010, 0x00ff0000, 0x00ff0000, 0x90ff2010};
        f32 uv[8] = {0};
        mb_quad4(&mb, p, uv, c);
    }
    g_pool_r = mb_finish(&mb, "red light pool");
}

void atmos_glow_green(Vec3 p, f32 size) {
    if (g_glow_g) draw_billboard(g_glow_g, p, v3_sub(g_atmos_eye, p), size);
}

void atmos_glow_blue(Vec3 p, f32 size) {
    if (g_glow_b) draw_billboard(g_glow_b, p, v3_sub(g_atmos_eye, p), size);
}

void atmos_pool_green(Vec3 p, f32 r) {
    if (!g_pool_g) return;
    Mat4 m = {{r, 0, 0, 0, 0, 1, 0, 0, 0, 0, r, 0, p.x, p.y + 0.66f, p.z, 1}};
    r_draw_model(g_pool_g, &m);
}

/* the day (0.24 - 0.78) runs at half speed, the night at double speed; the sunrise and the sunset take 20 % less time than
 * that and the plain day and night get it (x DAY_STRETCH: the whole day is as long as before) */
#define DAY_STRETCH 1.143f
f32 atmos_day_rate(f32 tod) {
    f32 t = tod - floorf(tod), r = t > 0.24f && t < 0.78f ? 0.5f : 2.0f;
    int dusk = (t > 0.232f && t < 0.33f) || (t > 0.60f && t < 0.79f); /* (atmos_dusk's windows) */
    return r / DAY_LENGTH * (dusk ? 1.25f : 1.0f / DAY_STRETCH);
}

/* time of day: colour of the light and where the sun is */
DayTime atmos_daytime(f32 tod) {
    static const struct { f32 t; u32 c; } key[] = {
        {0.00f, 0x5274d2}, {0.20f, 0x5274d2}, {0.245f, 0x7a90c8}, {0.29f, 0xffd8a0}, {0.36f, 0xffffff}, /* nights a bit lighter; 22-12: a clear */
        {0.66f, 0xffffff}, {0.725f, 0xffc488}, {0.775f, 0x7a88c8}, {0.83f, 0x5274d2}, {1.00f, 0x5274d2}, /* blue moonlight (film nights) */
    };
    DayTime d;
    f32 tod_ = tod; /* (with the day's number) */
    tod -= floorf(tod);
    d.dusk_tod = tod_;
    d.tod = tod;
    d.tint = 0xffffff;
    for (int i = 0; i + 1 < (int)(sizeof key / sizeof key[0]); i++)
        if (tod >= key[i].t && tod <= key[i + 1].t) {
            d.tint = lerp_rgb(key[i].c, key[i + 1].c, (tod - key[i].t) / (key[i + 1].t - key[i].t));
            break;
        }
    int dk;
    f32 du = atmos_dusk(tod_, &dk);
    if (du > 0) d.tint = lerp_rgb(d.tint, k_dusk[dk].tint, du);
    f32 lum = (0.30f * (f32)((d.tint >> 16) & 255) + 0.59f * (f32)((d.tint >> 8) & 255) + 0.11f * (f32)(d.tint & 255)) / 255.0f; /* (how
                                                                                                * light it looks: the blue counts little) */
    d.night = CLAMP((0.82f - lum) / 0.45f, 0.0f, 1.0f);
    f32 a = (tod - 0.25f) * 6.2831853f; /* rises in the east (+x), sets in the west */
    d.sun = v3_norm(v3(cosf(a) * 0.85f, sinf(a), 0.42f));
    return d;
}

static void draw_billboard(const Model *m, Vec3 c, Vec3 dir_to_cam, f32 r) {
    Vec3 f = v3_norm(dir_to_cam), u = v3_cross(v3(0, 1, 0), f);
    if (v3_len(u) < 1e-3f) u = v3(1, 0, 0);
    u = v3_norm(u);
    Vec3 v = v3_cross(f, u);
    Mat4 mm = {{u.x * r, u.y * r, u.z * r, 0, v.x * r, v.y * r, v.z * r, 0, f.x * r, f.y * r, f.z * r, 0, c.x, c.y, c.z, 1}};
    r_draw_model(m, &mm);
}

/* a dome over the sky, see-through (a 0..1), a little inside it (k), turned so its +x points at (cx, cz) */
static void sky_over(const Model *d, const Mat4 *m, f32 k, f32 a, f32 cx, f32 cz) {
    Mat4 r = *m;
    f32 R = m->m[0] * k;
    r.m[0] = cx * R, r.m[1] = 0, r.m[2] = cz * R;
    r.m[4] = 0, r.m[5] = R, r.m[6] = 0;
    r.m[8] = -cz * R, r.m[9] = 0, r.m[10] = cx * R;
    r_model_alpha((u8)(CLAMP(a, 0.0f, 1.0f) * 254.0f));
    r_draw_model(d, &r);
    r_model_alpha(255);
}

void atmos_dusk_fog(f32 tod, Vec3 fwd, f32 outdoors, u32 *fogc, f32 *fog0, f32 *fog1) {
    int kind;
    f32 du = atmos_dusk(tod, &kind) * outdoors;
    g_atmos_dusk_now = du;
    if (du <= 0) return;
    Vec3 s = atmos_daytime(tod).sun;
    f32 l = sqrtf((s.x * s.x + s.z * s.z) * (fwd.x * fwd.x + fwd.z * fwd.z)) + 1e-4f;
    u32 c = lerp_rgb(k_dusk[kind].lo, k_dusk[kind].sun, 0.85f * dusk_sun(CLAMP((s.x * fwd.x + s.z * fwd.z) / l, -1.0f, 1.0f)));
    *fogc = lerp_rgb(*fogc, c, du);
    *fog0 += (3.0f - *fog0) * du;
    *fog1 += (MIN(*fog1, 330.0f) - *fog1) * du;
}

void atmos_sky(Vec3 eye, f32 radius, const DayTime *dt, f32 space) {
    if (!g_sky) return;
    Mat4 m = {{radius, 0, 0, 0, 0, radius, 0, 0, 0, 0, radius, 0, eye.x, eye.y - radius * 0.03f, eye.z, 1}};
    r_fog(0);
    int lv = (int)(space * SPACE_LV + 0.5f) - 1; /* (the starry dome's opacity step; -1 = none) */
    if (lv >= SPACE_LV - 1 && g_space[SPACE_LV - 1]) { /* all the way up: only the night sky */
        r_draw_model(g_space[SPACE_LV - 1], &m);
        r_fog(1);
        return;
    }
    const Model *ks = g_atmos_sky_kind > 0 && g_atmos_sky_kind < 3 ? g_sky_kind[g_atmos_sky_kind] : NULL;
    r_draw_model(ks && g_atmos_sky_a > 0.98f ? ks : g_sky, &m);
    if (ks && g_atmos_sky_a > 0.02f && g_atmos_sky_a <= 0.98f) sky_over(ks, &m, 0.99f, g_atmos_sky_a, 1, 0); /* (fading in: no jump) */
    Vec3 s = dt ? dt->sun : v3_norm(v3(SUN[0], SUN[1], SUN[2]));
    if (lv >= 0 && g_space[lv]) r_draw_model(g_space[lv], &m); /* (between: fading in - over the blue sky, under the sun) */
    if (space > 0.5f) { r_fog(1); return; }
    if (lv < 0 && dt && dt->night > 0.3f && g_atmos_cloud < 0.6f) { /* 22-12: a starry sky at night on the island too (not behind clouds) */
        int sl = (int)((dt->night - 0.3f) / 0.7f * (1.0f - g_atmos_cloud) * (SPACE_LV / 2) + 0.5f) - 1;
        Mat4 sm = m; /* (a little inside the sky's dome: the same size, they fought over every pixel) */
        for (int i = 0; i < 11; i += 5) sm.m[i] *= 0.97f;
        if (sl >= 0 && g_space[sl]) r_draw_model(g_space[sl], &sm);
    }
    int dk = 0;
    f32 du = dt ? atmos_dusk(dt->dusk_tod, &dk) * (1.0f - space) : 0.0f;
    if (du > 0.01f && g_dusk[dk]) { /* the coloured haze, its bright side to the sun */
        f32 l = sqrtf(s.x * s.x + s.z * s.z) + 1e-4f;
        sky_over(g_dusk[dk], &m, 0.955f, du, s.x / l, s.z / l);
    }
    f32 sk = g_atmos_sun_k;
    if (s.y > -0.12f && sk > 0.05f) { /* the sun: big soft halo + small bright core (22-12: bigger on a tropical day, faint behind clouds) */
        Vec3 c = v3_add(eye, v3_scale(s, radius * 0.9f));
        draw_billboard(g_sun, c, v3_scale(s, -1.0f), radius * 0.12f * sk);
        draw_billboard(g_sun, c, v3_scale(s, -1.0f), radius * 0.04f * sk);
    }
    if (dt && s.y < 0.15f && g_atmos_cloud < 0.8f) { /* the moon opposite the sun (22-12: bigger, a cold halo round it) */
        Vec3 mo = v3_norm(v3(-s.x, -s.y, s.z)), c = v3_add(eye, v3_scale(mo, radius * 0.9f));
        if (g_moon_halo) draw_billboard(g_moon_halo, c, v3_scale(mo, -1.0f), radius * 0.16f);
        draw_billboard(g_moon, c, v3_scale(mo, -1.0f), radius * 0.05f);
    }
    int cl = (int)(g_atmos_cloud * CLOUD_LV + 0.5f) - 1;
    if (cl >= 0 && g_cloud[cl]) { /* 22-12: the clouds, drifting round */
        f32 c = cosf(g_atmos_cloud_rot), sn = sinf(g_atmos_cloud_rot);
        Mat4 cm = {{c * radius, 0, -sn * radius, 0, 0, radius, 0, 0, sn * radius, 0, c * radius, 0, eye.x, eye.y - radius * 0.03f, eye.z, 1}};
        r_draw_model(g_cloud[cl], &cm);
    }
    if (g_atmos_rain > 0.01f && g_grey[0]) sky_over(g_grey[0], &m, 0.88f, g_atmos_rain * 0.95f, 1, 0); /* the fog bank of a downpour */
    if (g_atmos_storm > 0.01f && g_grey[1]) sky_over(g_grey[1], &m, 0.87f, g_atmos_storm * 0.95f, 1, 0);
    r_fog(1);
}

void atmos_moonpath(Vec3 eye, const DayTime *dt, f32 sea_y, f32 k) {
    if (!g_moonpath || !dt || k < 0.05f || eye.y < sea_y - 0.5f) return;
    Vec3 s = dt->sun, mo = v3_norm(v3(-s.x, -s.y, s.z));
    if (mo.y < 0.02f) return;
    Vec3 f = v3_norm(v3(mo.x, 0, mo.z)), side = v3(-f.z, 0, f.x);
    f32 L = 900.0f, W = 22.0f * k;
    Vec3 o = v3(eye.x + f.x * 20.0f, sea_y + 0.35f, eye.z + f.z * 20.0f);
    Mat4 m = {{f.x * L, 0, f.z * L, 0, 0, 1, 0, 0, side.x * W, 0, side.z * W, 0, o.x, o.y, o.z, 1}};
    r_fog(0);
    r_depth_write(0);
    r_blend_add(1);
    r_draw_model(g_moonpath, &m);
    r_blend_add(0);
    r_depth_write(1);
    r_fog(1);
}

void atmos_glow(Vec3 p, f32 size, f32 strength) {
    (void)strength;
    if (g_glow) draw_billboard(g_glow, p, v3_sub(g_atmos_eye, p), size);
}

void atmos_pool(Vec3 p, f32 r) {
    if (!g_pool) return;
    Mat4 m = {{r, 0, 0, 0, 0, 1, 0, 0, 0, 0, r, 0, p.x, p.y + 0.66f, p.z, 1}};
    r_draw_model(g_pool, &m);
}

void atmos_beam(const World *w, Vec3 car, Vec3 f, f32 k) {
    if (!g_cone || k <= 0.01f) return;
    static Mat4 bones[BEAM_R * BEAM_C];
    const f32 L = 88.0f, A0 = 3.5f;
    Vec3 s = v3(-f.z, 0, f.x);
    f32 cut = L, prev = car.y;
    for (int pass = 0; pass < 2; pass++) { /* (a drop / step found on the way: the whole cone again, shorter - it fades out there too) */
        int again = 0;
        prev = car.y;
        for (int r = 0; r < BEAM_R && !again; r++) {
            f32 t = (f32)r / (BEAM_R - 1), pa = r ? A0 + (cut - A0) * powf((f32)(r - 1) / (BEAM_R - 1), 1.15f) : A0, along = A0 + (cut - A0) * powf(t, 1.15f), hw = (2.6f + along * 0.30f) * (0.6f + 0.4f * k);
            for (int c = 0; c < BEAM_C; c++) {
                f32 cu = -1.0f + 2.0f * c / (BEAM_C - 1);
                Vec3 q = v3_add(car, v3_add(v3_scale(f, along), v3_scale(s, cu * hw)));
                GroundHit g;
                f32 y = world_ground(w, q.x, q.z, MAX(prev, car.y) + 8.0f, &g) ? g.y : prev - 0.5f;
                if (y < -0.6f) y = -0.6f; /* (the sea's surface) */
                if (c == BEAM_C / 2) {
                    if (pass == 0 && r > 0 && fabsf(y - prev) > 2.0f + 1.1f * (along - pa)) { /* (steeper than any hill: a cliff, a wall) */ cut = MAX(A0 + 2.0f, along - 4.0f); again = 1; break; }
                    prev = y;
                }
                q.y = y + 0.58f; /* (roads are drawn 0.45 over the collision: always on top of the surface) */
                Vec3 u = v3(t, 0, cu);
                Mat4 *m = &bones[r * BEAM_C + c];
                *m = m4_identity();
                m->m[12] = q.x - u.x, m->m[13] = q.y - u.y, m->m[14] = q.z - u.z;
            }
        }
        if (!again) break;
    }
    Mat4 id = m4_identity();
    if (plat_getenv("BRW_LOGBEAM")) LOG("beam: k %.2f cut %.1f car %.1f %.1f %.1f row5 %.1f %.1f %.1f", k, cut, car.x, car.y, car.z, bones[5 * BEAM_C + 2].m[12] + 5.0f / 11, bones[5 * BEAM_C + 2].m[13], bones[5 * BEAM_C + 2].m[14]);
    r_skin_alpha((u8)(255.0f * CLAMP(k, 0.0f, 1.0f))); /* (fades in with the dark; no depth writes) */
    r_blend_add(1);
    for (int l = 0; l < 2; l++) r_draw_skinned(g_cone, &id, bones, BEAM_R * BEAM_C); /* (twice: the night tint comes after) */
    r_blend_add(0);
    r_skin_alpha(255);
}

void atmos_pool_dir(Vec3 p, Vec3 f, f32 rl, f32 rw) {
    if (!g_beam) return;
    Mat4 m = {{f.x * rl, 0, f.z * rl, 0, 0, 1, 0, 0, -f.z * rw, 0, f.x * rw, 0, p.x, p.y + 1.1f, p.z, 1}}; /* (a bit higher: bumps hid it) */
    r_draw_model(g_beam, &m);
}

void atmos_shadow(Vec3 p, f32 yaw, f32 rx, f32 rz) {
    if (!g_shadow) return;
    f32 c = cosf(yaw), s = sinf(yaw);
    /* pushed a little away from the sun so it peeks out from under the object */
    f32 off = MIN(rx, rz) * 0.35f;
    Mat4 m = {{c * rz, 0, -s * rz, 0, 0, 1, 0, 0, s * rx, 0, c * rx, 0, p.x - SUN[0] * off, p.y + 0.62f, p.z - SUN[2] * off, 1}};
    r_draw_model(g_shadow, &m);
}

f32 atmos_space(Vec3 eye) {
    f32 k = CLAMP((eye.y - 240.0f) / 160.0f, 0.0f, 1.0f);
    return k * k * (3.0f - 2.0f * k);
}

/* round 58f: the orange glow queue (the Ice Planet's dome, antennas, chainsaw blades) - flushed after the screen tint */
static int og_level(Vec3 p, f32 k, f32 range) {
    f32 d = v3_len(v3_sub(p, g_atmos_eye));
    k *= CLAMP((range - d) / (range * 0.4f), 0.0f, 1.0f);
    return (int)(k * OG_LV + 0.5f) - 1;
}

static void og_add(Vec3 a, Vec3 b, f32 size, f32 k, f32 range, int line, int col) {
    int lv = og_level(line ? v3_scale(v3_add(a, b), 0.5f) : a, k, range);
    if (lv < 0 || g_nog >= OG_MAX) return;
    g_og[g_nog].a = a, g_og[g_nog].b = b, g_og[g_nog].size = size, g_og[g_nog].lv = MIN(lv, OG_LV - 1), g_og[g_nog].line = line;
    g_og[g_nog].col = col;
    g_nog++;
}
void atmos_oglow(Vec3 p, f32 size, f32 k, f32 range) { og_add(p, p, size, k, range, 0, 0); }
void atmos_oglow_line(Vec3 a, Vec3 b, f32 width, f32 k, f32 range) { og_add(a, b, width, k, range, 1, 0); }
void atmos_gglow(Vec3 p, f32 size, f32 k, f32 range) { og_add(p, p, size, k, range, 0, 1); }
void atmos_gglow_line(Vec3 a, Vec3 b, f32 width, f32 k, f32 range) { og_add(a, b, width, k, range, 1, 1); }
void atmos_rglow(Vec3 p, f32 size, f32 k, f32 range) { og_add(p, p, size, k, range, 0, 2); }
void atmos_yglow(Vec3 p, f32 size, f32 k, f32 range) { og_add(p, p, size, k, range, 0, 3); }
void atmos_yglow_line(Vec3 a, Vec3 b, f32 width, f32 k, f32 range) { og_add(a, b, width, k, range, 1, 3); }
void atmos_wglow(Vec3 p, f32 size, f32 k, f32 range) { og_add(p, p, size, k, range, 0, 4); }
void atmos_bglow(Vec3 p, f32 size, f32 k, f32 range) { og_add(p, p, size, k, range, 0, 5); }
void atmos_rpool(Vec3 p, f32 r) { og_add(p, p, r, 1.0f, 1e9f, 2, 2); }
void atmos_oglow_flush(void) {
    if (!g_nog) return;
    r_fog(0);
    r_depth_write(0);
    r_blend_add(1);
    for (int i = 0; i < g_nog; i++) {
        if (g_og[i].line == 2) { /* a red pool on the ground */
            Vec3 p = g_og[i].a;
            f32 r = g_og[i].size;
            Mat4 m = {{r, 0, 0, 0, 0, 1, 0, 0, 0, 0, r, 0, p.x, p.y + 0.7f, p.z, 1}};
            if (g_pool_r) r_draw_model(g_pool_r, &m);
            continue;
        }
        if (!g_og[i].line) {
            if (g_og_disc[g_og[i].col][g_og[i].lv]) draw_billboard(g_og_disc[g_og[i].col][g_og[i].lv], g_og[i].a, v3_sub(g_atmos_eye, g_og[i].a), g_og[i].size);
            continue;
        }
        Model *m = g_og_strip[g_og[i].col][g_og[i].lv];
        Vec3 a = g_og[i].a, d = v3_sub(g_og[i].b, a), mid = v3_add(a, v3_scale(d, 0.5f));
        Vec3 u = v3_cross(d, v3_sub(g_atmos_eye, mid));
        if (!m || v3_len(u) < 1e-4f) continue;
        u = v3_scale(v3_norm(u), g_og[i].size);
        Vec3 n = v3_norm(v3_cross(u, d));
        Mat4 mm = {{u.x, u.y, u.z, 0, d.x, d.y, d.z, 0, n.x, n.y, n.z, 0, a.x, a.y, a.z, 1}};
        r_draw_model(m, &mm);
    }
    r_blend_add(0);
    r_depth_write(1);
    r_fog(1);
    g_nog = 0;
}
