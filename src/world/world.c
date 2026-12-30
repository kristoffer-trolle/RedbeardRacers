#include "world.h"

#include <stdlib.h>
#include <string.h>

#include "../render/render.h"
#include "../platform/platform.h"

#ifdef BRW_N3DS /* (New 3DS: they follow the view distance, which follows the frame time - r_view_dist) */
#define SMALL_DIST (max_dist * 0.5f)
#define MID_DIST (max_dist * 0.65f)
#elif defined(__3DS__)
#define SMALL_DIST 160.0f /* small things (props, lamps, fences) are only drawn this near (3DS: fewer draw calls) */
#define MID_DIST 200.0f   /* 3DS: medium things too (the palms: 4-5 parts each, ~170 draw calls a frame) */
#else
#define SMALL_DIST (max_dist > 700.0f ? max_dist * 0.57f : 340.0f) /* (the PC: the view distance can be chosen) */
#define MID_DIST 1e9f
#endif

static int is_solid(const char *s) {
    return !(strstr(s, "go_thru") || strstr(s, "trig") || strstr(s, "chck") || !strcmp(s, "exit"));
}

static void build_grid(World *w, Arena *a) {
    Vec3 mn = v3(1e30f, 1e30f, 1e30f), mx = v3(-1e30f, -1e30f, -1e30f);
    for (int i = 0; i < w->ntris * 3; i++) {
        const CollTri *t = &w->tris[i / 3];
        Vec3 p = w->verts[i % 3 == 0 ? t->a : i % 3 == 1 ? t->b : t->c];
        mn = v3(MIN(mn.x, p.x), MIN(mn.y, p.y), MIN(mn.z, p.z));
        mx = v3(MAX(mx.x, p.x), MAX(mx.y, p.y), MAX(mx.z, p.z));
    }
    if (!w->ntris) mn = mx = v3(0, 0, 0);
    w->bmin = mn;
    w->bmax = mx;
    w->cell = 24.0f;
    w->gx0 = mn.x;
    w->gz0 = mn.z;
    w->gw = (int)((mx.x - mn.x) / w->cell) + 1;
    w->gh = (int)((mx.z - mn.z) / w->cell) + 1;
    int ncell = w->gw * w->gh;
    w->cell_first = (u32 *)arena_alloc(a, sizeof(u32) * (ncell + 1), 4);
    if (!w->cell_first) return;
    memset(w->cell_first, 0, sizeof(u32) * (ncell + 1));
    /* two passes: count, then fill (classic counting sort, no dynamic arrays) */
    for (int pass = 0; pass < 2; pass++) {
        u32 *fill = pass ? (u32 *)malloc(sizeof(u32) * (size_t)ncell) : NULL;
        if (pass) {
            if (!fill) return;
            for (int c = 0; c < ncell; c++) fill[c] = w->cell_first[c];
        }
        for (int i = 0; i < w->ntris; i++) {
            const CollTri *t = &w->tris[i];
            Vec3 p0 = w->verts[t->a], p1 = w->verts[t->b], p2 = w->verts[t->c];
            int x0 = (int)((MIN(p0.x, MIN(p1.x, p2.x)) - w->gx0) / w->cell);
            int x1 = (int)((MAX(p0.x, MAX(p1.x, p2.x)) - w->gx0) / w->cell);
            int z0 = (int)((MIN(p0.z, MIN(p1.z, p2.z)) - w->gz0) / w->cell);
            int z1 = (int)((MAX(p0.z, MAX(p1.z, p2.z)) - w->gz0) / w->cell);
            for (int z = z0; z <= z1; z++)
                for (int x = x0; x <= x1; x++) {
                    int c = z * w->gw + x;
                    if (pass)
                        w->cell_tris[fill[c]++] = (u16)i;
                    else
                        w->cell_first[c + 1]++;
                }
        }
        if (!pass) {
            for (int c = 0; c < ncell; c++) w->cell_first[c + 1] += w->cell_first[c];
            w->cell_tris = (u16 *)arena_alloc(a, sizeof(u16) * (w->cell_first[ncell] + 1), 2);
            if (!w->cell_tris) return;
        }
        free(fill);
    }
}

void world_finalize(World *w, Arena *a) {
    w->surf_solid = (u8 *)arena_alloc(a, (size_t)w->nsurf + 1, 1);
    for (int i = 0; i < w->nsurf; i++) w->surf_solid[i] = (u8)is_solid(w->surf_names[i]);
    w->tri_n = (Vec3 *)arena_alloc(a, sizeof(Vec3) * (w->ntris ? w->ntris : 1), 4);
    for (int i = 0; i < w->ntris; i++) {
        const CollTri *t = &w->tris[i];
        w->tri_n[i] = v3_norm(v3_cross(v3_sub(w->verts[t->b], w->verts[t->a]),
                                       v3_sub(w->verts[t->c], w->verts[t->a])));
    }
    build_grid(w, a);
}


/* Sphere vs frustum using the 6 planes of clip = view_proj (Gribb/Hartmann). */
int frustum_sphere(const Mat4 *vp, Vec3 c, f32 r) {
    static Mat4 last; /* 22-12: the planes of the last matrix kept (called ~100 times a frame with the same one: 6 sqrt each) */
    static f32 pl[6][5];
    static int have;
    if (!have || memcmp(&last, vp, sizeof last)) {
        const f32 *m = vp->m;
        for (int p = 0; p < 6; p++) {
            int row = p >> 1;
            f32 s = (p & 1) ? -1.0f : 1.0f;
            pl[p][0] = m[3] + s * m[row], pl[p][1] = m[7] + s * m[4 + row], pl[p][2] = m[11] + s * m[8 + row];
            pl[p][3] = m[15] + s * m[12 + row];
            pl[p][4] = sqrtf(pl[p][0] * pl[p][0] + pl[p][1] * pl[p][1] + pl[p][2] * pl[p][2]);
        }
        last = *vp, have = 1;
    }
    for (int p = 0; p < 6; p++)
        if ((pl[p][0] * c.x + pl[p][1] * c.y + pl[p][2] * c.z + pl[p][3]) / pl[p][4] < -r) return 0;
    return 1;
}

static struct { const Model *m; int n, parts; } g_ds[64];
static int g_nds, g_drawstats;
void world_drawstats(void) { g_drawstats = 1, g_nds = 0; }

/* 18-12: the title screen's drone (title.c). What the camera is inside, or what stands in the sight line from the camera down to
 * Redbeard, is drawn see-through (FADE_A) at the end of the 3D picture (world_draw_faded) - the palms, the towers, the hideout's
 * roof - instead of hiding him. The test is on the model's own box (bmin/bmax, in the instance's space), not its sphere. Not faded:
 * what he himself stands in or on (the ground, the yard), and the huge terrain pieces. */
#define FADE_A 70
#define MAX_FADED 48
static int g_cut;
static Vec3 g_cut_eye, g_cut_hero;
static struct { const Model *m; const Mat4 *xf; } g_faded[MAX_FADED];
static int g_nfaded;
void world_cutaway(int on, Vec3 eye, Vec3 hero) { g_cut = on, g_cut_eye = eye, g_cut_hero = hero; }
static Vec3 to_local(const Mat4 *xf, Vec3 p) { /* (axes at right angles, any scale) */
    Vec3 d = v3_sub(p, v3(xf->m[12], xf->m[13], xf->m[14])), o;
    f32 *op = &o.x;
    for (int k = 0; k < 3; k++) {
        Vec3 c = v3(xf->m[4 * k], xf->m[4 * k + 1], xf->m[4 * k + 2]);
        op[k] = v3_dot(c, d) / MAX(v3_dot(c, c), 1e-6f);
    }
    return o;
}
/* does the segment a->b (model space) go through one of the model's triangles? (the hideout around the yard: its box holds him) */
static int seg_hits_tris(const Model *m, Vec3 a, Vec3 b) {
    f32 s = 1.0f / (f32)(1 << m->h->pos_frac);
    Vec3 d = v3_sub(b, a);
    for (u32 i = 0; i + 2 < m->h->nidx; i += 3) {
        const s16 *p0 = m->verts[m->idx[i]].pos, *p1 = m->verts[m->idx[i + 1]].pos, *p2 = m->verts[m->idx[i + 2]].pos;
        Vec3 v0 = v3(p0[0] * s, p0[1] * s, p0[2] * s);
        Vec3 e1 = v3(p1[0] * s - v0.x, p1[1] * s - v0.y, p1[2] * s - v0.z), e2 = v3(p2[0] * s - v0.x, p2[1] * s - v0.y, p2[2] * s - v0.z);
        Vec3 pv = v3_cross(d, e2);
        f32 det = v3_dot(e1, pv);
        if (fabsf(det) < 1e-8f) continue;
        f32 inv = 1.0f / det;
        Vec3 tv = v3_sub(a, v0);
        f32 u = v3_dot(tv, pv) * inv;
        if (u < 0 || u > 1) continue;
        Vec3 qv = v3_cross(tv, e1);
        f32 v = v3_dot(d, qv) * inv;
        if (v < 0 || u + v > 1) continue;
        f32 t = v3_dot(e2, qv) * inv;
        if (t > 0 && t < 1) return 1;
    }
    return 0;
}
static int cut_fades(const WorldInst *wi, const Model *m) {
    static int lg = -1;
    if (lg < 0) lg = plat_getenv("BRW_LOGCUT") != NULL;
    if (wi->radius > 120.0f) return 0;
    const f32 *lo = m->h->bmin, *hi = m->h->bmax;
    Vec3 hl = to_local(&wi->xf, v3_add(g_cut_hero, v3(0, 2.5f, 0)));
    if (hl.x > lo[0] && hl.x < hi[0] && hl.y > lo[1] && hl.y < hi[1] && hl.z > lo[2] && hl.z < hi[2]) { /* (he is in it) */
        /* then its real triangles: the sight lines to his head and to his middle (cached, a fresh look every 4th frame) */
        static struct { const WorldInst *wi; int hit, age; } c[8];
        int k = 0;
        while (k < 8 && c[k].wi && c[k].wi != wi) k++;
        if (k == 8) k = 0, c[0].wi = NULL;
        if (c[k].wi != wi || ++c[k].age >= 4) {
            Vec3 a = to_local(&wi->xf, g_cut_eye);
            int hit = seg_hits_tris(m, a, to_local(&wi->xf, v3_add(g_cut_hero, v3(0, 5.0f, 0)))) ||
                      seg_hits_tris(m, a, to_local(&wi->xf, v3_add(g_cut_hero, v3(0, 2.5f, 0))));
            if (lg && hit != c[k].hit) LOG("cut: %s r %.0f - he is in its box, the sight line %s it", m->name ? m->name : "?", (double)wi->radius, hit ? "goes through" : "misses");
            c[k].wi = wi, c[k].hit = hit, c[k].age = 0;
        }
        return c[k].hit;
    }
    /* the segment camera -> just above his head, against the box grown by 2 (slabs) */
    Vec3 a = to_local(&wi->xf, g_cut_eye), b = to_local(&wi->xf, v3_add(g_cut_hero, v3(0, 7.0f, 0)));
    f32 t0 = 0, t1 = 0.92f, *pa = &a.x, *pb = &b.x;
    for (int k = 0; k < 3; k++) {
        f32 d = pb[k] - pa[k], l = lo[k] - 2.0f, h = hi[k] + 2.0f;
        if (fabsf(d) < 1e-6f) {
            if (pa[k] < l || pa[k] > h) return 0;
            continue;
        }
        f32 u = (l - pa[k]) / d, v = (h - pa[k]) / d;
        if (u > v) { f32 x = u; u = v; v = x; }
        t0 = MAX(t0, u), t1 = MIN(t1, v);
        if (t0 > t1) return 0;
    }
    return 1;
}
void world_draw_faded(void) {
    if (!g_nfaded) return;
    r_depth_write(0);
    r_model_alpha(FADE_A);
    for (int i = 0; i < g_nfaded; i++) r_draw_model(g_faded[i].m, g_faded[i].xf);
    r_model_alpha(255);
    r_depth_write(1);
    g_nfaded = 0;
}

void world_draw(const World *w, const Mat4 *vp, Vec3 eye, f32 max_dist, u32 *drawn) {
    u32 n = 0;
    g_nfaded = 0;
    f32 pl[6][4]; /* the frustum planes, normalised once per frame (not per instance: 6 sqrt each) */
    for (int p = 0; p < 6; p++) {
        const f32 *m = vp->m;
        int row = p >> 1;
        f32 s = (p & 1) ? -1.0f : 1.0f;
        f32 a = m[3] + s * m[row], b = m[7] + s * m[4 + row], cc = m[11] + s * m[8 + row], d = m[15] + s * m[12 + row];
        f32 il = 1.0f / sqrtf(a * a + b * b + cc * cc);
        pl[p][0] = a * il, pl[p][1] = b * il, pl[p][2] = cc * il, pl[p][3] = d * il;
    }
    /* 14-12: below the Ice Planet's top its things (dome, bases, ...) can't be seen - its body hides them. Far off it is drawn shrunk
     * and nearer without depth writes, so they showed through it ("the planet is see-through from below"): skip them */
    const int planet = w->planet_m != NULL; /* (22-12: the planet test only when there is a planet) */
    for (int i = 0; i < w->ninst; i++) {
        const WorldInst *wi = &w->inst[i];
        if (wi->hidden) continue;
        if (planet && world_planet_hides(w, eye, wi->pos)) continue;
        Vec3 d = v3_sub(wi->pos, eye);
        /* small things (palms, props, houses) fade into the haze earlier: far fewer draw calls */
        f32 lim = (wi->radius < 45.0f ? MIN(max_dist, SMALL_DIST) : wi->radius < 70.0f ? MIN(max_dist, MID_DIST) : max_dist) + wi->radius, dd = v3_dot(d, d);
        if (dd > lim * lim) continue;
        int out = 0;
        for (int p = 0; p < 6 && !out; p++)
            out = pl[p][0] * wi->pos.x + pl[p][1] * wi->pos.y + pl[p][2] * wi->pos.z + pl[p][3] < -wi->radius;
        if (out) continue;
        /* level of detail: far away use the coarse model */
        const Model *m = (wi->lod && dd > wi->lod_dist * wi->lod_dist) ? wi->lod : wi->model;
        if (g_cut && g_nfaded < MAX_FADED && cut_fades(wi, m)) { /* (the title's drone: drawn see-through at the end) */
            g_faded[g_nfaded].m = m, g_faded[g_nfaded].xf = &wi->xf, g_nfaded++;
            continue;
        }
        r_draw_model(m, &wi->xf);
        n++;
        if (g_drawstats) { /* test (BRW_DRAWSTATS): which models cost the draw calls */
            int k = 0;
            while (k < g_nds && g_ds[k].m != m) k++;
            if (k == g_nds && g_nds < 64) g_ds[g_nds].m = m, g_ds[g_nds].n = 0, g_ds[g_nds].parts = 0, g_nds++;
            if (k < g_nds) { /* (calls as the 3DS makes them: a run of same-texture parts back to back is one - model_sort_parts) */
                g_ds[k].n++;
                for (int p = 0; p < m->h->nparts; p++) {
                    if (!m->parts[p].count) continue;
                    u32 t = m->parts[p].mat < m->h->nmats ? m->tex[m->parts[p].mat] : 0, end = m->parts[p].first + m->parts[p].count;
                    while (p + 1 < m->h->nparts && m->parts[p + 1].first == end && (m->parts[p + 1].mat < m->h->nmats ? m->tex[m->parts[p + 1].mat] : 0) == t) end += m->parts[++p].count;
                    g_ds[k].parts++;
                }
            }
        }
    }
    if (drawn) *drawn = n;
    if (g_drawstats && ++g_drawstats > 2) { /* (one frame) */
        int total = 0;
        for (int k = 0; k < g_nds; k++) total += g_ds[k].parts;
        LOG("drawstats: %d draws from %d models", total, g_nds);
        for (int r = 0; r < 18; r++) {
            int b = -1;
            for (int k = 0; k < g_nds; k++) if (g_ds[k].parts >= 0 && (b < 0 || g_ds[k].parts > g_ds[b].parts)) b = k;
            if (b < 0) break;
            LOG("  %4d draws  %3d x %s (%d parts)", g_ds[b].parts, g_ds[b].n, g_ds[b].m->name ? g_ds[b].m->name : "?", g_ds[b].m->h->nparts);
            g_ds[b].parts = -1;
        }
        g_drawstats = 0;
    }
}

/* ---- terrain heightfield ---- */

f32 hf_get(const HeightField *f, f32 x, f32 z) {
    f32 fx = (x - f->x0) / f->cell, fz = (z - f->z0) / f->cell;
    fx = CLAMP(fx, 0.0f, (f32)(f->nx - 1) - 0.001f);
    fz = CLAMP(fz, 0.0f, (f32)(f->nz - 1) - 0.001f);
    int ix = (int)fx, iz = (int)fz;
    f32 tx = fx - ix, tz = fz - iz;
    const f32 *r0 = f->h + iz * f->nx + ix, *r1 = r0 + f->nx;
    return (r0[0] * (1 - tx) + r0[1] * tx) * (1 - tz) + (r1[0] * (1 - tx) + r1[1] * tx) * tz;
}

static const HeightField *hf_at(const World *w, f32 x, f32 z) {
    for (int i = 0; i < 2; i++) {
        const HeightField *f = &w->hf[i];
        if (f->nx && x >= f->x0 && z >= f->z0 && x <= f->x0 + (f->nx - 1) * f->cell &&
            z <= f->z0 + (f->nz - 1) * f->cell)
            return f;
    }
    return NULL;
}

/* 1 if any corner of the cell under (x,z) is tunnel roof */
static int hf_roof(const HeightField *f, f32 x, f32 z) {
    if (!f->roof) return 0;
    int ix = CLAMP((int)((x - f->x0) / f->cell), 0, f->nx - 2), iz = CLAMP((int)((z - f->z0) / f->cell), 0, f->nz - 2);
    const u8 *r = f->roof + iz * f->nx + ix;
    return r[0] | r[1] | r[f->nx] | r[f->nx + 1];
}

/* lowest tunnel-roof corner of the cell under (x,z), or -1e30 when there is no roof */
static f32 hf_roof_floor(const HeightField *f, f32 x, f32 z) {
    f32 lo = 1e30f;
    if (!f->roof) return -1e30f;
    int ix = CLAMP((int)((x - f->x0) / f->cell), 0, f->nx - 2), iz = CLAMP((int)((z - f->z0) / f->cell), 0, f->nz - 2);
    int k0 = iz * f->nx + ix, ks[4] = {k0, k0 + 1, k0 + f->nx, k0 + f->nx + 1};
    int all = 1;
    for (int i = 0; i < 4; i++)
        if (f->roof[ks[i]]) lo = MIN(lo, f->h[ks[i]]);
        else all = 0;
    if (all && lo < 1e29f) { /* round 68: solid rock all round (the volcano's flank over the tunnel): the surface right here counts -
                              * on a steep slope the lowest corner was well above where he stood, the ground was ignored and he fell
                              * through the mountain */
        f32 fx = CLAMP((x - f->x0) / f->cell - (f32)ix, 0.0f, 1.0f), fz = CLAMP((z - f->z0) / f->cell - (f32)iz, 0.0f, 1.0f);
        f32 h = (f->h[ks[0]] * (1 - fx) + f->h[ks[1]] * fx) * (1 - fz) + (f->h[ks[2]] * (1 - fx) + f->h[ks[3]] * fx) * fz;
        return MIN(lo, h);
    }
    return lo > 1e29f ? -1e30f : lo;
}

int world_terrain_ex(const World *w, f32 x, f32 z, f32 *h, Vec3 *n, int *roof) {
    const HeightField *f = hf_at(w, x, z);
    if (!f) return 0;
    if (roof) *roof = hf_roof(f, x, z);
    *h = hf_get(f, x, z);
    if (n) {
        f32 e = f->cell;
        f32 dx = hf_get(f, x + e, z) - hf_get(f, x - e, z), dz = hf_get(f, x, z + e) - hf_get(f, x, z - e);
        *n = v3_norm(v3(-dx, 2 * e, -dz));
    }
    return 1;
}

/* how far p is out past the edge of the sea (0: over the terrain) */
f32 world_sea_out(const World *w, Vec3 p) {
    f32 best = 1e9f;
    for (int i = 0; i < 2; i++) {
        const HeightField *f = &w->hf[i];
        if (!f->nx) continue;
        f32 dx = MAX(MAX(f->x0 - p.x, p.x - (f->x0 + (f->nx - 1) * f->cell)), 0.0f), dz = MAX(MAX(f->z0 - p.z, p.z - (f->z0 + (f->nz - 1) * f->cell)), 0.0f);
        best = MIN(best, dx + dz);
    }
    return best;
}

int world_terrain(const World *w, f32 x, f32 z, f32 *h, Vec3 *n) { return world_terrain_ex(w, x, z, h, n, NULL); }

int world_in_lava(const World *w, Vec3 p) {
    if (w->lava_r <= 0) return 0;
    f32 dx = p.x - w->lava_c.x, dz = p.z - w->lava_c.z;
    if (dx * dx + dz * dz < w->lava_r * w->lava_r && p.y < w->lava_y + 1.5f && p.y > w->lava_y - 12.0f) return 1; /* (the crater floor is 9 under the surface) */
    for (int i = 0; i < w->nlava; i++) {
        f32 ex = p.x - w->lava_pts[i].x, ez = p.z - w->lava_pts[i].z, r = w->lava_w[i] * 0.85f;
        if (ex * ex + ez * ez < r * r && p.y < w->lava_pts[i].y + 1.5f && p.y > w->lava_pts[i].y - 4.0f) return 1;
    }
    return 0;
}

static int cell_range(const World *w, f32 x0, f32 z0, f32 x1, f32 z1, int *cx0, int *cz0, int *cx1, int *cz1) {
    *cx0 = MAX(0, (int)((x0 - w->gx0) / w->cell));
    *cz0 = MAX(0, (int)((z0 - w->gz0) / w->cell));
    *cx1 = MIN(w->gw - 1, (int)((x1 - w->gx0) / w->cell));
    *cz1 = MIN(w->gh - 1, (int)((z1 - w->gz0) / w->cell));
    return w->cell_first && *cx0 <= *cx1 && *cz0 <= *cz1;
}

int world_ground(const World *w, f32 x, f32 z, f32 from_y, GroundHit *hit) {
    int cx0, cz0, cx1, cz1, found = 0, terr = 0; /* (terr: the terrain won - its normal is worked out at the end) */
    f32 best = -1e30f, th;
    if (world_mine(w, v3(x, from_y, z))) { /* 21-12: the mine - its flat floor (the blocks are walls, floor to ceiling) */
        if (from_y < MINE_Y0 - 0.5f) return 0;
        hit->y = MINE_Y0, hit->n = v3(0, 1, 0), hit->surf = 1;
        return 1;
    }
    const HeightField *hf = hf_at(w, x, z);
    /* tunnel roof cells count as ground only for things already up on the rock; inside the
     * tunnel (or at its mouth, where the terrain slopes from road to roof) the tunnel's own
     * triangles are the floor */
    int under_roof = hf && from_y < hf_roof_floor(hf, x, z) - 1.0f;
    if (!under_roof && world_terrain(w, x, z, &th, NULL) && th <= from_y) { /* (22-12: its normal only if the terrain wins, below) */
        best = th;
        hit->y = th;
        hit->surf = 0;
        found = terr = 1;
    }
    if (!cell_range(w, x, z, x, z, &cx0, &cz0, &cx1, &cz1)) {
        if (!found && under_roof && world_terrain(w, x, z, &th, NULL) && th <= from_y) hit->y = th, hit->surf = 0, found = terr = 1;
        if (terr) world_terrain(w, x, z, &th, &hit->n);
        return found;
    }
    const u32 c = (u32)(cz0 * w->gw + cx0);
    for (u32 k = w->cell_first[c]; k < w->cell_first[c + 1]; k++) {
        int ti = w->cell_tris[k];
        const CollTri *t = &w->tris[ti];
        if (!w->surf_solid[t->surf]) continue;
        Vec3 n = w->tri_n[ti];
        if (n.y > -0.3f && n.y < 0.3f) continue; /* walls are not floors */
        Vec3 a = w->verts[t->a], b = w->verts[t->b], cc = w->verts[t->c];
        if (MIN(a.y, MIN(b.y, cc.y)) > from_y + 0.01f || MAX(a.y, MAX(b.y, cc.y)) < best - 0.01f) continue; /* (22-12: can't be the answer) */
        /* barycentric test in XZ */
        f32 d = (b.z - cc.z) * (a.x - cc.x) + (cc.x - b.x) * (a.z - cc.z);
        if (d > -1e-6f && d < 1e-6f) continue;
        f32 l1 = ((b.z - cc.z) * (x - cc.x) + (cc.x - b.x) * (z - cc.z)) / d;
        f32 l2 = ((cc.z - a.z) * (x - cc.x) + (a.x - cc.x) * (z - cc.z)) / d;
        f32 l3 = 1.0f - l1 - l2;
        if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
        f32 y = l1 * a.y + l2 * b.y + l3 * cc.y;
        if (y <= from_y && y > best) {
            best = y;
            hit->y = y;
            hit->n = n.y < 0 ? v3_scale(n, -1.0f) : n;
            hit->surf = t->surf;
            found = 1, terr = 0;
        }
    }
    /* round 68: under a roof cell but with no tunnel floor close below: that is the volcano's steep flank (a roof corner higher
     * up the slope), not the tunnel - the ground he stands on counts (before he fell through the mountain) */
    if (under_roof && (!found || best < from_y - 8.0f) && world_terrain(w, x, z, &th, NULL) && th <= from_y && th > best) {
        hit->y = th;
        hit->surf = 0;
        found = terr = 1;
    }
    if (terr) world_terrain(w, x, z, &th, &hit->n);
    return found;
}

static Vec3 closest_on_tri(Vec3 p, Vec3 a, Vec3 b, Vec3 c) {
    /* Ericson, Real-Time Collision Detection 5.1.5 */
    Vec3 ab = v3_sub(b, a), ac = v3_sub(c, a), ap = v3_sub(p, a);
    f32 d1 = v3_dot(ab, ap), d2 = v3_dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    Vec3 bp = v3_sub(p, b);
    f32 d3 = v3_dot(ab, bp), d4 = v3_dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    f32 vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return v3_add(a, v3_scale(ab, d1 / (d1 - d3)));
    Vec3 cp = v3_sub(p, c);
    f32 d5 = v3_dot(ab, cp), d6 = v3_dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    f32 vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return v3_add(a, v3_scale(ac, d2 / (d2 - d6)));
    f32 va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0)
        return v3_add(b, v3_scale(v3_sub(c, b), (d4 - d3) / ((d4 - d3) + (d5 - d6))));
    f32 sum = va + vb + vc;
    if (!(fabsf(sum) > 1e-12f)) return a; /* 19-12: a flat (zero-area) triangle - 1/0 gave NaN: the 3DS car went to the Ice Planet */
    f32 den = 1.0f / sum;
    return v3_add(a, v3_add(v3_scale(ab, vb * den), v3_scale(ac, vc * den)));
}

/* 22-12: can the terrain under the sphere be a wall at all? A probe below needs ground higher than y - 0.65 r + 0.3; the bilinear
 * ground never rises above the highest grid corner under the circle - on flat ground and roads the 24 probes are skipped */
static int terrain_may_wall(const World *w, Vec3 c, f32 r) {
    const HeightField *f = &w->hf[0];
    if (!f->nx || c.x - r < f->x0 || c.z - r < f->z0 || c.x + r > f->x0 + (f->nx - 1) * f->cell || c.z + r > f->z0 + (f->nz - 1) * f->cell)
        return 1;
    int ix0 = (int)((c.x - r - f->x0) / f->cell), ix1 = (int)((c.x + r - f->x0) / f->cell) + 1;
    int iz0 = (int)((c.z - r - f->z0) / f->cell), iz1 = (int)((c.z + r - f->z0) / f->cell) + 1;
    ix0 = MAX(ix0, 0), iz0 = MAX(iz0, 0), ix1 = MIN(ix1, f->nx - 1), iz1 = MIN(iz1, f->nz - 1);
    const f32 lim = c.y - 0.65f * r + 0.3f - 0.01f;
    for (int z = iz0; z <= iz1; z++)
        for (int x = ix0; x <= ix1; x++)
            if (f->h[z * f->nx + x] > lim) return 1;
    return 0;
}

int world_push_sphere(const World *w, Vec3 *center, f32 r, f32 max_ny, Vec3 *push_n) {
    int cx0, cz0, cx1, cz1, hits = 0;
    Vec3 acc = v3(0, 0, 0);
    if (world_mine(w, *center)) { /* 21-12: the mine's blocks - circles out of squares (3 passes), the ceiling */
        (void)max_ny;
        for (int it = 0; it < 3; it++) {
            int ix = (int)floorf((center->x - MINE_X0) / MINE_CS), iz = (int)floorf((center->z - MINE_Z0) / MINE_CS), any = 0;
            for (int dz = -1; dz <= 1; dz++)
                for (int dx = -1; dx <= 1; dx++) {
                    f32 x0 = MINE_X0 + (ix + dx) * MINE_CS, z0 = MINE_Z0 + (iz + dz) * MINE_CS;
                    if (!world_mine_solid(w, x0 + 0.5f * MINE_CS, z0 + 0.5f * MINE_CS)) continue;
                    f32 qx = CLAMP(center->x, x0, x0 + MINE_CS), qz = CLAMP(center->z, z0, z0 + MINE_CS);
                    f32 ex = center->x - qx, ez = center->z - qz, d2 = ex * ex + ez * ez;
                    if (d2 >= r * r) continue;
                    f32 d = sqrtf(d2);
                    Vec3 n = d > 1e-4f ? v3(ex / d, 0, ez / d) : v3(0, 0, dz ? (f32)-dz : -1.0f);
                    if (d <= 1e-4f && dx) n = v3((f32)-dx, 0, 0);
                    center->x += n.x * (r - d), center->z += n.z * (r - d);
                    acc = v3_add(acc, n), hits++, any = 1;
                }
            if (!any) break;
        }
        if (center->y + r > MINE_Y0 + MINE_H) center->y = MINE_Y0 + MINE_H - r, acc = v3_add(acc, v3(0, -1, 0)), hits++;
        if (push_n) *push_n = acc;
        return hits;
    }
    /* terrain: probe 8 directions; where the ground rises above the lower half of the
     * sphere it is a wall (cliff, canyon side) and pushes us back */
    f32 th;
    if (world_terrain(w, center->x, center->z, &th, NULL) && th < center->y + r * 1.5f && terrain_may_wall(w, *center, r)) { /* else: in a tunnel */
        for (int it = 0; it < 3; it++) {
            Vec3 push = v3(0, 0, 0);
            int any = 0;
            static const f32 kdir[8][2] = {{1, 0}, {0.70710678f, 0.70710678f}, {0, 1}, {-0.70710678f, 0.70710678f},
                                           {-1, 0}, {-0.70710678f, -0.70710678f}, {0, -1}, {0.70710678f, -0.70710678f}};
            for (int k = 0; k < 8; k++) {
                f32 dx = kdir[k][0], dz = kdir[k][1];
                for (f32 s = 0.35f; s <= 1.01f; s += 0.325f) {
                    f32 h;
                    int roof = 0;
                    if (!world_terrain_ex(w, center->x + dx * r * s, center->z + dz * r * s, &h, NULL, &roof)) continue;
                    if (roof) continue; /* rock over a tunnel / cave mouth: the tunnel triangles are the walls */
                    /* a wall only where the ground rises steeper than ~45 degrees within the probe */
                    f32 over = h - (center->y - r - 0.5f) - r * s - 0.8f; /* rise > run + 0.8 */
                    if (over > 0 && h < center->y + r * 3.0f) { /* rock high above = a tunnel roof, not a wall */
                        push = v3_add(push, v3(-dx * (1.05f - s) * r * 0.5f, 0, -dz * (1.05f - s) * r * 0.5f));
                        any = 1;
                        break;
                    }
                }
            }
            if (!any) break;
            *center = v3_add(*center, push);
            acc = v3_add(acc, push);
            hits++;
        }
    }
    if (!cell_range(w, center->x - r, center->z - r, center->x + r, center->z + r, &cx0, &cz0, &cx1, &cz1))
    { if (push_n) *push_n = acc; return hits; }
    for (int cz = cz0; cz <= cz1; cz++)
        for (int cx = cx0; cx <= cx1; cx++) {
            u32 c = (u32)(cz * w->gw + cx);
            for (u32 k = w->cell_first[c]; k < w->cell_first[c + 1]; k++) {
                int ti = w->cell_tris[k];
                const CollTri *t = &w->tris[ti];
                if (!w->surf_solid[t->surf]) continue;
                if (fabsf(w->tri_n[ti].y) > max_ny) continue;
                f32 pd = v3_dot(v3_sub(*center, w->verts[t->a]), w->tri_n[ti]); /* (22-12: the plane farther than r - so is the triangle) */
                if (pd >= r || pd <= -r) continue;
                Vec3 q = closest_on_tri(*center, w->verts[t->a], w->verts[t->b], w->verts[t->c]);
                Vec3 d = v3_sub(*center, q);
                f32 dd = v3_dot(d, d);
                if (!f32_ok(dd) || dd >= r * r || dd < 1e-8f) continue; /* (19-12: a NaN from a flat triangle is skipped, not pushed by) */
                f32 dist = sqrtf(dd);
                Vec3 n = v3_scale(d, 1.0f / dist);
                *center = v3_add(*center, v3_scale(n, r - dist));
                acc = v3_add(acc, n);
                hits++;
            }
        }
    if (push_n) *push_n = acc;
    return hits;
}

/* First hit along segment a->b against solid triangles; returns fraction 0..1 (1 = clear).
 * Moller-Trumbore per triangle, candidates from the grid cells under the segment's bbox. */
f32 world_raycast(const World *w, Vec3 a, Vec3 b) {
    int cx0, cz0, cx1, cz1;
    f32 best = 1.0f;
    if (world_mine(w, a) || world_mine(w, b)) { /* 21-12: the mine - march through its cells (and its floor and ceiling) */
        Vec3 d = v3_sub(b, a);
        int steps = (int)(v3_len(d) / 0.5f) + 1;
        for (int i = 1; i <= steps; i++) {
            f32 t = (f32)i / steps;
            Vec3 p = v3_add(a, v3_scale(d, t));
            if (p.y < MINE_Y0 || p.y > MINE_Y0 + MINE_H || world_mine_solid(w, p.x, p.z)) return (f32)(i - 1) / steps;
        }
        return 1.0f;
    }
    { /* terrain: march the segment */
        f32 len = v3_len(v3_sub(b, a));
        int steps = (int)(len / 2.0f) + 1;
        for (int i = 1; i <= steps; i++) {
            f32 t = (f32)i / steps, h;
            Vec3 p = v3_add(a, v3_scale(v3_sub(b, a), t));
            if (world_terrain(w, p.x, p.z, &h, NULL) && p.y < h + 0.5f && h - p.y < 8.0f) {
                best = MAX(0.0f, t - 1.0f / steps);
                break;
            }
        }
    }
    if (!cell_range(w, MIN(a.x, b.x), MIN(a.z, b.z), MAX(a.x, b.x), MAX(a.z, b.z), &cx0, &cz0, &cx1, &cz1))
        return 1.0f;
    Vec3 d = v3_sub(b, a);
    for (int cz = cz0; cz <= cz1; cz++)
        for (int cx = cx0; cx <= cx1; cx++) {
            u32 c = (u32)(cz * w->gw + cx);
            for (u32 k = w->cell_first[c]; k < w->cell_first[c + 1]; k++) {
                const CollTri *t = &w->tris[w->cell_tris[k]];
                if (!w->surf_solid[t->surf]) continue;
                { /* (22-12: both ends on one side of the triangle's plane - no hit; much cheaper than the full test) */
                    Vec3 tn = w->tri_n[w->cell_tris[k]], q = w->verts[t->a];
                    f32 da = v3_dot(v3_sub(a, q), tn), db = v3_dot(v3_sub(b, q), tn);
                    if ((da > 1e-4f && db > 1e-4f) || (da < -1e-4f && db < -1e-4f)) continue;
                }
                Vec3 p0 = w->verts[t->a], e1 = v3_sub(w->verts[t->b], p0), e2 = v3_sub(w->verts[t->c], p0);
                Vec3 pv = v3_cross(d, e2);
                f32 det = v3_dot(e1, pv);
                if (det > -1e-6f && det < 1e-6f) continue;
                f32 inv = 1.0f / det;
                Vec3 tv = v3_sub(a, p0);
                f32 u = v3_dot(tv, pv) * inv;
                if (u < 0 || u > 1) continue;
                Vec3 qv = v3_cross(tv, e1);
                f32 v = v3_dot(d, qv) * inv;
                if (v < 0 || u + v > 1) continue;
                f32 tt = v3_dot(e2, qv) * inv;
                if (tt > 0 && tt < best) best = tt;
            }
        }
    return best;
}

/* 18-12: rooms (see World.rooms) */
void world_add_room(World *w, const Mat4 *xf, f32 hx, f32 hz, f32 y0, f32 y1, f32 door_hw, f32 door_h) {
    if (w->nrooms >= (int)(sizeof w->rooms / sizeof w->rooms[0])) return;
    int k = w->nrooms++;
    w->rooms[k].c = m4_point(xf, v3(0, 0, 0));
    w->rooms[k].ax = v3_norm(v3(xf->m[0], 0, xf->m[2]));
    w->rooms[k].az = v3_norm(v3(xf->m[8], 0, xf->m[10]));
    w->rooms[k].hx = hx, w->rooms[k].hz = hz, w->rooms[k].y0 = y0, w->rooms[k].y1 = y1;
    w->rooms[k].door_hw = door_hw, w->rooms[k].door_h = door_h;
}

int world_room_hides(const World *w, Vec3 eye, Vec3 p) {
    for (int k = 0; k < w->nrooms; k++) {
        const __typeof__(w->rooms[0]) *r = &w->rooms[k];
        Vec3 ce = v3_sub(eye, r->c), cp = v3_sub(p, r->c);
        f32 ex = v3_dot(ce, r->ax), ez = v3_dot(ce, r->az), px = v3_dot(cp, r->ax), pz = v3_dot(cp, r->az);
        /* inside: a little in from the walls (a figure in the doorway counts as outside - always drawn) */
        int ie = fabsf(ex) < r->hx - 0.3f && fabsf(ez) < r->hz - 0.3f && eye.y > r->y0 - 1.0f && eye.y < r->y1;
        int ip = fabsf(px) < r->hx - 1.5f && fabsf(pz) < r->hz - 1.5f && p.y > r->y0 - 1.0f && p.y < r->y1;
        if (ie == ip) continue;
        /* through the door? the line eye -> the figure's middle crosses the front wall's plane (z = -hz) in the door's opening
         * (widened by a figure's half width) */
        f32 py = p.y + 2.0f, dz = pz - ez;
        if (fabsf(dz) < 1e-3f) return 1;
        f32 t = (-r->hz - ez) / dz;
        if (t < 0.0f || t > 1.0f) return 1;
        f32 x = ex + (px - ex) * t, y = eye.y + (py - eye.y) * t;
        if (fabsf(x) > r->door_hw + 1.5f || y > r->y0 + r->door_h + 2.0f) return 1;
    }
    return 0;
}
