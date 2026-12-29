#include "signfont.h"
#include "signfont_data.h"
#include "../render/render.h"

static u32 g_sf_tex;
static u8 g_sf_px[SF_W * SF_H * 4]; /* (only while uploading) */

static u32 sf_tex(void) {
    if (g_sf_tex) return g_sf_tex;
    for (int i = 0; i < SF_W * SF_H; i++) {
        g_sf_px[i * 4] = g_sf_px[i * 4 + 1] = g_sf_px[i * 4 + 2] = 255; /* (white outside too: no dark rim when filtered) */
        g_sf_px[i * 4 + 3] = k_sf_bits[i >> 3] >> (7 - (i & 7)) & 1 ? 255 : 0;
    }
    return g_sf_tex = r_texture_create_rgba(SF_W, SF_H, g_sf_px);
}

static u32 next(const char **s) {
    const u8 *p = (const u8 *)*s;
    u32 c = *p++;
    if (c >= 0xC0 && c < 0xE0 && *p) c = (c & 31) << 6 | (*p++ & 63u);
    *s = (const char *)p;
    return (c >= 'a' && c <= 'z') || c == 0xE6 || c == 0xF8 || c == 0xE5 ? c - 32 : c;
}
static int find(u32 c) {
    for (int i = 0; i < SF_N; i++) if (k_sf_cp[i] == c) return i;
    return -1;
}

f32 sign_text(MeshBuilder *mb, int font, const char *t, Vec3 c, Vec3 r, Vec3 up, f32 h, f32 maxw, u32 ink) {
    const f32 GAP = 1.5f, SPACE = 6.0f;
    f32 w = -GAP, sq = 1.0f;
    for (const char *p = t; *p;) { int g = find(next(&p)); w += (g < 0 ? SPACE : k_sf[font][g][2]) + GAP; }
    u32 tex = sf_tex();
    if (w <= 0 || !tex) return 0;
    f32 k = h / SF_CAP; /* world units per picture pixel */
    if (maxw > 0 && w * k > maxw) {
        sq = MAX(maxw / (w * k), 0.8f);
        if (w * k * sq > maxw) k = maxw / (w * sq);
    }
    f32 x = -0.5f * w;
    mb_texture(mb, tex);
    for (const char *p = t; *p;) {
        int g = find(next(&p));
        if (g < 0) { x += SPACE + GAP; continue; }
        const u8 *b = k_sf[font][g];
        f32 x0 = (x - 0.5f) * k * sq, x1 = (x + b[2] + 0.5f) * k * sq, y0 = (-0.5f * SF_CAP - 2.0f) * k, y1 = 0.5f * SF_CAP * k;
        f32 u0 = (b[0] - 0.5f) / SF_W, u1 = (b[0] + b[2] + 0.5f) / SF_W, v0 = (f32)b[1] / SF_H, v1 = (f32)(b[1] + SF_CAP + 2) / SF_H;
        Vec3 a = v3_add(c, v3_scale(r, x0)), e = v3_add(c, v3_scale(r, x1));
        mb_quad_uv(mb, v3_add(e, v3_scale(up, y0)), v3_add(e, v3_scale(up, y1)), v3_add(a, v3_scale(up, y1)), v3_add(a, v3_scale(up, y0)), u1, v1, u0, v0, ink, 1.0f);
        x += b[2] + GAP;
    }
    mb_texture(mb, 0);
    return w * k * sq;
}
