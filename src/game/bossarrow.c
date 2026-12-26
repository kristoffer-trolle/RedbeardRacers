/* the event bosses' edge arrows (see bossarrow.h) */
#include "bossarrow.h"
#include "brine.h"
#include "army.h"
#include "chief.h"
#include "peds.h"
#include "../render/render.h"
#include <math.h>

/* an arrow of little squares (only axis-aligned quads in the 2D pass): a short shaft and a chevron, tip at (x, y) pointing (dx, dy) */
static void arrow(f32 x, f32 y, f32 dx, f32 dy, f32 sc, u32 rgb) {
    const f32 L = 11.0f * sc, q = 2.6f * sc;
    f32 px = -dy, py = dx; /* (across) */
    for (int pass = 0; pass < 2; pass++) { /* a dark outline under, the colour on top */
        f32 s = pass ? q : q + 2.0f * sc;
        u32 c = pass ? (rgb << 8) | 0xff : 0x000000c0;
        for (int i = 0; i <= 6; i++) { /* the shaft */
            f32 t = L * i / 6.0f;
            r_quad2d(x - dx * t - s * 0.5f, y - dy * t - s * 0.5f, s, s, 0, 0, 0, 0, 0, c);
        }
        for (int i = 1; i <= 4; i++) { /* the chevron's two arms */
            f32 t = L * 0.55f * i / 4.0f;
            for (int sd = -1; sd <= 1; sd += 2)
                r_quad2d(x - dx * t + px * t * sd - s * 0.5f, y - dy * t + py * t * sd - s * 0.5f, s, s, 0, 0, 0, 0, 0, c);
        }
    }
}

static void point_at(const Play *p, Vec3 at, int sw, int sh, f32 sc, u32 rgb) {
    Vec3 d = v3_sub(at, p->eye);
    f32 fx = p->cam_fwd.x, fz = p->cam_fwd.z, fl = sqrtf(fx * fx + fz * fz);
    if (fl < 1e-4f) return;
    fx /= fl, fz /= fl;
    f32 ahead = d.x * fx + d.z * fz, right = d.x * -fz + d.z * fx;
    f32 dl = sqrtf(ahead * ahead + right * right);
    if (dl < 1e-3f) return;
    f32 dx = right / dl, dy = -ahead / dl; /* (on the screen: right is +x, ahead is up) */
    f32 m = 22.0f * sc, hx = sw * 0.5f - m, hy = sh * 0.5f - m;
    f32 k = fminf(hx / fmaxf(fabsf(dx), 1e-3f), hy / fmaxf(fabsf(dy), 1e-3f)); /* (out to the edge of the box) */
    arrow(sw * 0.5f + dx * k, sh * 0.5f + dy * k, dx, dy, sc, rgb);
}

void bossarrow_hud(const Play *p, int sw, int sh, f32 sc) {
    Vec3 at;
    if (brine_where(&at)) point_at(p, at, sw, sh, sc, 0xa040ff);
    int si = peds_shadow(p->peds);
    if (si >= 0 && p->peds->p[si].active && p->peds->p[si].hp > 0) point_at(p, p->peds->p[si].a.pos, sw, sh, sc, 0xff2020);
    if (army_song(&at)) point_at(p, at, sw, sh, sc, 0x3080ff);
    if (chief_where(&at)) point_at(p, at, sw, sh, sc, 0xffd820); /* (19-12: the islanders' chief - yellow) */
}
