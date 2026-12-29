#include "blocktext.h"
#include "lang.h"
#include "../asset/signfont.h"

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
    /* (px was the size of a letter's pixel: a letter is 5 of them high) */
    return sign_text(mb, SF_SANS, t, v3_add(c, v3_scale(n, depth + 0.01f)), r, v3(0, 1, 0), 5.4f * px, maxw, ink) > 0 ? px : 0;
}
