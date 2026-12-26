/* The portals (see portal.h): one in the space base, one on the Ice Planet. Round 57: always on (the frozen Ice Planet man
 * who had to be thawed first is gone), 3x wide, and each one turned its own way (World.portal_f = its
 * exit side): Redbeard - on foot or in a car - goes into one from either side and comes out of the other one's exit side. */
#include "portal.h"
#include <math.h>
#include "atmos.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"
#include "../platform/platform.h"

#define SWIRL_R 4.8f   /* the swirl's model radius - drawn stretched to fill the opening: */
#define SWIRL_RX (PORTAL_HALF - 0.4f)
#define SWIRL_RY ((PORTAL_POSTH + PORTAL_HALF - 0.6f) * 0.5f)
#define SWIRL_Y (SWIRL_RY + 0.3f) /* its centre over the portal's floor */

static Model *g_swirl, *g_swirl2;
static const Sound *g_whoosh;
static f32 g_cool, g_glow;

static const Sound *synth(Arena *a, int n) {
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, (size_t)n * sizeof(s16), 32);
    if (!s || !d) return NULL;
    u32 r = 99u;
    f32 lp = 0, ph = 0;
    for (int i = 0; i < n; i++) {
        f32 t = (f32)i / 22050.0f, v;
        r = r * 1664525u + 1013904223u;
        f32 nz = (f32)((r >> 9) & 0xffff) / 32768.0f - 1.0f;
        { /* the portal: a rising, shimmering whoosh */
            f32 env = MIN(1.0f, t / 0.15f) * expf(-t / 0.7f);
            lp += (nz - lp) * (0.05f + 0.25f * MIN(1.0f, t / 1.2f));
            ph += (300.0f + 900.0f * t) / 22050.0f;
            v = env * (1.4f * lp + 0.25f * sinf(6.2831853f * ph) * sinf(t * 40.0f));
        }
        d[i] = (s16)CLAMP(v * 26000.0f, -32000.0f, 32000.0f);
    }
    s->data = d;
    s->n = n;
    s->rate = 22050;
    return s;
}

/* a swirl disc (both faces): spiral arms in icy colours (white, pale/cold blue - round 54, before rainbow), see-through,
 * white in the middle */
static Model *make_swirl(Arena *a, int arms, f32 twist, u8 alpha) {
    MeshBuilder mb;
    if (!mb_begin(&mb, a, SWIRL_R + 1.0f)) return NULL;
    mb.alpha_rgb = 1;
    static const u32 col[6] = {0x9fd8ff, 0x3a8cff, 0xd8f0ff, 0x1c5ad8, 0x7fe6ff, 0x5aa8f0};
    const int NA = 24, NR = 4;
    for (int i = 0; i < NR; i++)
        for (int j = 0; j < NA; j++) {
            f32 r0 = SWIRL_R * i / NR, r1 = SWIRL_R * (i + 1) / NR;
            f32 a0 = 6.2831853f * j / NA, a1 = 6.2831853f * (j + 1) / NA;
            Vec3 p[4];
            u32 c[4];
            f32 rr[4] = {r0, r1, r1, r0}, aa[4] = {a0, a0, a1, a1};
            for (int k = 0; k < 4; k++) {
                f32 an = aa[k] + rr[k] * twist;
                p[k] = v3(cosf(an) * rr[k], sinf(an) * rr[k], 0);
                int band = (int)((aa[k] / 6.2831853f) * arms * 2.0f) & 1;
                u32 base = col[(int)((aa[k] / 6.2831853f) * 6.0f) % 6];
                u32 rgb = band ? base : 0xf4faff;
                f32 al = alpha * (1.0f - 0.35f * rr[k] / SWIRL_R);
                if (rr[k] < 0.1f) rgb = 0xffffff, al = 230;
                c[k] = ((u32)al << 24) | rgb;
            }
            f32 uv[8] = {0};
            mb_quad4(&mb, p, uv, c);
            Vec3 q[4] = {p[0], p[3], p[2], p[1]};
            u32 cq[4] = {c[0], c[3], c[2], c[1]};
            mb_quad4(&mb, q, uv, cq);
        }
    return mb_finish(&mb, "portal swirl");
}

void portal_init(Arena *a, const char *root) {
    (void)root;
    g_swirl = make_swirl(a, 3, 0.45f, 190);
    g_swirl2 = make_swirl(a, 5, -0.7f, 120);
    g_whoosh = synth(a, 40000);
    g_cool = g_glow = 0;
}

void portal_update(Play *p, f32 dt) {
    World *w = p->w;
    Peds *ps = p->peds;
    PlayerState *G = p->pl;
    if (w->nportal < 2) return;
    g_cool -= dt;
    g_glow = MAX(0.0f, g_glow - dt);
    /* through a portal (from either side): out of the other one, on its exit side, facing away from it */
    if (g_cool > 0 || G->paused) return;
    int in_car = G->in_car;
    Vec3 at = in_car ? G->car.pos : G->hero.pos;
    if (!v3_ok(at)) return; /* 19-12: a NaN position failed every "too far" test and went through */
    for (int k = 0; k < 2; k++) {
        Vec3 d = v3_sub(at, w->portal_p[k]), f = w->portal_f[k], r = v3(f.z, 0, -f.x);
        f32 across = d.x * r.x + d.z * r.z, thru = d.x * f.x + d.z * f.z;
        if (fabsf(across) > PORTAL_HALF - (in_car ? 1.6f : 0.4f) || fabsf(thru) > (in_car ? 2.6f : 1.3f) || d.y < -2.0f || d.y > PORTAL_POSTH + PORTAL_HALF) continue;
        Vec3 o = w->portal_p[1 - k], fo = w->portal_f[1 - k], ro = v3(fo.z, 0, -fo.x);
        f32 side = CLAMP(across, -(PORTAL_HALF - 3.0f), PORTAL_HALF - 3.0f); /* (out at the same place across the opening) */
        Vec3 dest = v3_add(o, v3_add(v3_scale(ro, side), v3_add(v3_scale(fo, in_car ? 9.0f : 5.0f), v3(0, 0.4f, 0))));
        GroundHit gh;
        if (world_ground(w, dest.x, dest.z, dest.y + 3.0f, &gh)) dest.y = gh.y + (in_car ? 0.5f : 0.0f);
        f32 yaw = atan2f(-fo.z, fo.x); /* (forward = (cos, 0, -sin)) */
        if (in_car) {
            G->car.pos = dest;
            G->car.yaw = yaw;
            G->car.vy = 0;
            G->car.speed = MAX(fabsf(G->car.speed), 8.0f); /* (drives on out, forwards) */
        } else {
            G->hero.pos = dest;
            G->hero.yaw = yaw;
            G->hero.vel = v3(0, 0, 0);
        }
        for (int i = 0; i < MAX_PEDS; i++) { /* his hired soldiers come along */
            Ped *pd = &ps->p[i];
            if (!pd->active || !pd->merc || pd->state != PED_WALK || pd->riding) continue;
            if (v3_len(v3_sub(pd->a.pos, at)) > 70.0f) continue;
            pd->a.pos = v3_add(dest, v3_add(v3_scale(ro, play_rnd(-6, 6)), v3_add(v3_scale(fo, play_rnd(2, 8)), v3(0, 0.3f, 0))));
            pd->a.vel = v3(0, 0, 0);
        }
        combat_magic_size(p->cmb, v3_add(w->portal_p[k], v3(0, SWIRL_Y, 0)), 1.6f);
        combat_magic_size(p->cmb, v3_add(o, v3(0, SWIRL_Y, 0)), 1.6f);
        if (g_whoosh) snd_play(g_whoosh, 2.2f, 1.15f, 0, 0);
        if (p->sfx && p->sfx->magic) snd_play(p->sfx->magic, 1.0f, 1.0f, 0, 0); /* (round 64) */
        g_cool = 1.2f;
        g_glow = 1.0f;
        G->cam_snap = 1;
        LOG("portal: %s through portal %d at %.1f %.1f %.1f -> %.1f %.1f %.1f", in_car ? "car" : "hero", k, at.x, at.y, at.z, dest.x, dest.y, dest.z); /* (always: 18-12 a sudden trip to the Ice Planet) */
        break;
    }
}

void portal_swirl(Vec3 base, Vec3 f, f32 sz, double now) {
    Vec3 c = v3_add(base, v3(0, SWIRL_Y * sz, 0)), r = v3(f.z, 0, -f.x);
    f32 t = (f32)now;
    for (int l = 0; l < 2; l++) {
        const Model *m = l ? g_swirl2 : g_swirl;
        if (!m) continue;
        f32 an = l ? -t * 2.3f : t * 1.6f, s = (1.0f + 0.05f * sinf(t * 3.1f + l)) * (l ? 0.85f : 1.0f) * sz;
        f32 ca = cosf(an) * s, sa = sinf(an) * s, sx = SWIRL_RX / SWIRL_R, sy = SWIRL_RY / SWIRL_R;
        Vec3 ax = v3_add(v3_scale(r, ca * sx), v3(0, sa * sy, 0)), ay = v3_add(v3_scale(r, -sa * sx), v3(0, ca * sy, 0));
        Vec3 cc = v3_add(c, v3_scale(f, l ? 0.06f : -0.06f));
        Mat4 xf = {{ax.x, ax.y, ax.z, 0, ay.x, ay.y, ay.z, 0, f.x * s, 0, f.z * s, 0, cc.x, cc.y, cc.z, 1}};
        r_draw_model(m, &xf);
    }
    atmos_glow(c, 20.0f * sz, 0.8f);
}

void portal_draw(const Play *p) {
    const World *w = p->w;
    for (int k = 0; k < w->nportal && k < 2; k++) {
        Vec3 c = v3_add(w->portal_p[k], v3(0, SWIRL_Y, 0)), d = v3_sub(c, p->eye);
        if (v3_dot(d, d) > 300.0f * 300.0f || world_planet_hides(w, p->eye, c)) continue;
        Vec3 f = w->portal_f[k], r = v3(f.z, 0, -f.x);
        f32 t = (f32)p->now;
        for (int l = 0; l < 2; l++) {
            const Model *m = l ? g_swirl2 : g_swirl;
            if (!m) continue;
            f32 an = l ? -t * 2.3f : t * 1.6f, s = (1.0f + 0.05f * sinf(t * 3.1f + l)) * (l ? 0.85f : 1.0f) * (1.0f + g_glow * 0.1f);
            f32 ca = cosf(an) * s, sa = sinf(an) * s, sx = SWIRL_RX / SWIRL_R, sy = SWIRL_RY / SWIRL_R;
            /* (spun in its own plane, stretched to the opening's ellipse, then turned to the portal: x -> r, z -> f) */
            Vec3 ax = v3_add(v3_scale(r, ca * sx), v3(0, sa * sy, 0)), ay = v3_add(v3_scale(r, -sa * sx), v3(0, ca * sy, 0));
            Vec3 cc = v3_add(c, v3_scale(f, l ? 0.06f : -0.06f));
            Mat4 xf = {{ax.x, ax.y, ax.z, 0, ay.x, ay.y, ay.z, 0, f.x * s, 0, f.z * s, 0, cc.x, cc.y, cc.z, 1}};
            r_draw_model(m, &xf);
        }
        atmos_glow(c, 20.0f + g_glow * 8.0f, 0.8f);
    }
}

void portal_draw_planet(const World *w, Vec3 eye, f32 far, int fog) {
    if (!w->planet_m) return;
    Vec3 d = v3_sub(w->planet_c, eye);
    f32 dl = v3_len(d), R = w->planet_r;
    f32 lim = far * 0.97f - R, s = 1.0f;
    int over = d.x * d.x + d.z * d.z < (R + 40.0f) * (R + 40.0f) && eye.y > w->planet_c.y - 20.0f; /* (up on it) */
    if (!over && dl > lim) s = MAX(lim, 1.0f) / dl; /* far away: smaller and nearer - looks the same, inside the far plane */
#ifdef __3DS__
    if (s < 0.999f) return; /* round 62: 3DS - the far planet in the sky is not drawn: it needed the depth writes off and on again
                             * right after the sky, and on a real 3DS the whole world then drew without depth (the sea over the land,
                             * people through palms, things under the ground showing). (And a draw call less.) */
#endif
    const Model *m = s < 0.999f && w->planet_lo ? w->planet_lo : w->planet_m;
    Vec3 c = v3_add(eye, v3_scale(d, s));
    Mat4 xf = {{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, c.x, c.y, c.z, 1}};
    if (!fog || s < 0.999f) r_fog(0);
    if (s < 0.999f) r_depth_write(0); /* (the world in front of it draws over it) */
    r_draw_model(m, &xf);
    if (s < 0.999f) r_depth_write(1);
    r_fog(1);
}
