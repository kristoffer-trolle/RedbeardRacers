#include "blocktext.h"
#include "lang.h"
#include "signboard.h"

static u32 next_cp(const char **s) {
    const u8 *p = (const u8 *)*s;
    u32 c = *p++;
    if (c >= 0xE0 && p[0] && p[1]) c = (c & 15) << 12 | (p[0] & 63u) << 6 | (p[1] & 63u), p += 2;
    else if (c >= 0xC0 && p[0]) c = (c & 31) << 6 | (p[0] & 63u), p += 1;
    *s = (const char *)p;
    return c >= 'a' && c <= 'z' ? c - 32 : c == 0xE6 ? 0xC6 : c == 0xF8 ? 0xD8 : c == 0xE5 ? 0xC5 : c;
}

static Vec3 corner(Vec3 a, Vec3 b, int mx) { /* (the box's min / max corner from two opposite corners) */
    return mx ? v3(MAX(a.x, b.x), MAX(a.y, b.y), MAX(a.z, b.z)) : v3(MIN(a.x, b.x), MIN(a.y, b.y), MIN(a.z, b.z));
}

f32 block_text(MeshBuilder *mb, const char *en, Vec3 c, Vec3 r, Vec3 n, f32 px, f32 depth, f32 maxw, u32 ink) {
    const char *t = lang_tr(en);
    if (lang_has_cjk(t)) { /* one quad, the characters 7 letter pixels high (a Latin letter is 5) */
        f32 u1, v1, asp;
        u32 tex = lang_sign_tex(t, &u1, &v1, &asp);
        f32 h = 7.0f * px;
        if (maxw > 0 && h * asp > maxw) h = maxw / asp;
        if (!tex) return px;
        Vec3 cc = v3_add(c, v3_scale(n, depth + 0.01f)), rr = v3_scale(r, h * asp * 0.5f), up = v3(0, h * 0.5f, 0);
        mb_texture(mb, tex);
        mb_quad_uv(mb, v3_sub(v3_add(cc, rr), up), v3_add(v3_add(cc, rr), up), v3_add(v3_sub(cc, rr), up), v3_sub(v3_sub(cc, rr), up), u1, v1, 0, 0, ink, 1.0f);
        mb_texture(mb, 0);
        return h / 7.0f;
    }
    int cols = 0, w;
    for (const char *p = t; *p;) { signboard_glyph(next_cp(&p), &w); cols += w + 1; }
    if (cols > 0) cols--;
    if (maxw > 0 && cols * px > maxw) px = maxw / (f32)cols;
    Vec3 o = v3_add(c, v3_add(v3_scale(r, -cols * px * 0.5f), v3(0, -2.5f * px, 0))); /* (the bottom left corner) */
    int x = 0;
    for (const char *p = t; *p;) {
        const char *g = signboard_glyph(next_cp(&p), &w);
        for (int row = 0; row < 5; row++)
            for (int q = 0; q < w; q++) {
                if (g[row * w + q] != '1') continue;
                Vec3 a = v3_add(o, v3_add(v3_scale(r, (x + q) * px), v3(0, (4 - row) * px, 0)));
                Vec3 b = v3_add(a, v3_add(v3_add(v3_scale(r, px), v3(0, px, 0)), v3_scale(n, depth)));
                mb_box(mb, corner(a, b, 0), corner(a, b, 1), ink);
            }
        x += w + 1;
    }
    return px;
}
