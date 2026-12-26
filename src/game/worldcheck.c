/* World check (round 40): see worldcheck.h. Runs once over the finished world (no cost in normal play). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "worldcheck.h"
#include "../platform/platform.h"

enum { WC_ROAD_GAP, WC_ROAD_BURIED, WC_ROAD_STEP, WC_HOLE, WC_FLOAT, WC_SUNK, WC_SEE, WC_FALL, WC_KINDS };
static const char *k_name[WC_KINDS] = {"vej-kant over afgrund", "terræn stikker op gennem vejen", "hak i vejen",
                                       "hul i jorden", "svæver", "sunket ned i jorden",
                                       "synligt hul (man ser igennem)", "fald-igennem-hul"};

#define ROAD_HW 20.0f /* (worldgen.c: lane 13 + pavement 7) */
#define MAX_RAW 20000
#define MAX_SPOT 400
#define TOUR_MAX 48

typedef struct { Vec3 p, from; int kind; f32 sev; char what[48]; int count; } Spot;
static Spot *g_raw, *g_spot; /* (round 68: heap, only when the check runs - 1.7 MB of Wii MEM1 BSS before) */
static int g_nraw, g_nspot, g_ntour;
static char g_dir[256];

static void add(int kind, Vec3 p, Vec3 from, f32 sev, const char *what) {
    if (g_nraw >= MAX_RAW) return;
    Spot *s = &g_raw[g_nraw++];
    s->p = p, s->from = from, s->kind = kind, s->sev = sev, s->count = 1;
    snprintf(s->what, sizeof s->what, "%s", what ? what : "");
}

/* the road: edges over a drop, terrain poking up through it, sudden steps along it */
static void check_roads(const World *w) {
    for (int r = 0; r < w->nlroad; r++) {
        int first = w->lroad[r].first, n = w->lroad[r].n, loop = w->lroad[r].loop;
        for (int s = 0; s < n; s++) {
            Vec3 c = w->lane[first + s];
            Vec3 a = w->lane[first + (s > 0 ? s - 1 : (loop ? n - 1 : 0))], b = w->lane[first + (s + 1 < n ? s + 1 : (loop ? 0 : n - 1))];
            Vec3 d = v3_norm(v3(b.x - a.x, 0, b.z - a.z));
            if (d.x == 0 && d.z == 0) continue;
            Vec3 side = v3(-d.z, 0, d.x);
            Vec3 from = v3(c.x - d.x * 26.0f, c.y + 11.0f, c.z - d.z * 26.0f);
            for (int k = -1; k <= 1; k += 2) { /* beside the walkway: how far down is the ground? */
                for (int e = 0; e < 2; e++) {
                    f32 off = ROAD_HW + (e ? 6.0f : 2.0f);
                    Vec3 q = v3_add(c, v3_scale(side, off * k));
                    GroundHit g;
                    f32 th;
                    int has = world_ground(w, q.x, q.z, c.y + 3.0f, &g);
                    int ter = world_terrain(w, q.x, q.z, &th, NULL);
                    if (!has && (!ter || th < w->sea_level)) continue; /* (a bridge over the sea: water under it is fine) */
                    int roof = 0;
                    f32 rh;
                    if (world_terrain_ex(w, q.x, q.z, &rh, NULL, &roof) && roof) continue; /* (inside a tunnel: rock wall) */
                    if (world_terrain_ex(w, c.x, c.z, &rh, NULL, &roof) && roof) continue;
                    f32 gy = has ? g.y : -100.0f;
                    if (ter && th < w->sea_level && gy < w->sea_level) continue;
                    f32 drop = c.y - gy;
                    if (drop > 5.0f) add(WC_ROAD_GAP, q, from, MIN(drop, 40.0f), "");
                }
            }
            for (int k = -3; k <= 3; k++) { /* terrain above the road surface (it is drawn 0.45 over the terrain) */
                Vec3 q = v3_add(c, v3_scale(side, k * 5.5f));
                f32 th;
                int roof = 0;
                if (!world_terrain_ex(w, q.x, q.z, &th, NULL, &roof) || roof) continue;
                f32 up = th - (c.y + 0.45f);
                if (up > 0.15f && up < 9.0f) add(WC_ROAD_BURIED, q, from, up * 4.0f, "");
            }
            if (s + 1 < n) { /* a step between two samples (~4 apart) */
                f32 st = fabsf(b.y - c.y);
                if (st > 1.6f) add(WC_ROAD_STEP, c, from, st * 3.0f, "");
            }
        }
    }
}

/* holes: land where nothing at all catches a fall (not tunnel rock, not the sea) */
static void check_holes(const World *w) {
    for (int f = 0; f < 2; f++) {
        const HeightField *hf = &w->hf[f];
        if (!hf->nx) continue;
        for (int iz = 1; iz < hf->nz - 1; iz++)
            for (int ix = 1; ix < hf->nx - 1; ix++) {
                f32 x = hf->x0 + ix * hf->cell + hf->cell * 0.5f, z = hf->z0 + iz * hf->cell + hf->cell * 0.5f, th;
                int roof = 0;
                if (!world_terrain_ex(w, x, z, &th, NULL, &roof) || roof || th < w->sea_level + 0.5f) continue;
                GroundHit g;
                if (world_ground(w, x, z, th + 1.0f, &g) && g.y > w->sea_level - 12.0f) continue;
                if (world_ground(w, x, z, th + 60.0f, &g) && g.y > th + 1.0f) continue; /* (something built over it) */
                add(WC_HOLE, v3(x, th, z), v3(x - 22.0f, th + 18.0f, z - 22.0f), 10.0f, "");
            }
    }
}

/* placed things: floating over the ground, or sunk into it */
static void check_objects(const World *w) {
    for (int i = 0; i < w->ninst; i++) {
        const WorldInst *wi = &w->inst[i];
        const Model *m = wi->model;
        if (!m || wi->hidden || wi->radius > 30.0f || wi->radius < 0.6f || (m->h->flags & BRM_SKINNED)) continue;
        if (m->name && (strstr(m->name, "ladder") || strstr(m->name, "lid") || strstr(m->name, "dp_def") || strstr(m->name, "lookout"))) continue; /* (meant to hang / hover) */
        const BrmHeader *h = m->h;
        f32 ps = 1.0f / (f32)(1 << h->pos_frac);
        f32 y0 = 1e30f, y1 = -1e30f;
        for (u32 v = 0; v < h->nverts; v++) {
            const s16 *p = m->verts[v].pos;
            Vec3 q = m4_point(&wi->xf, v3(p[0] * ps, p[1] * ps, p[2] * ps));
            y0 = MIN(y0, q.y), y1 = MAX(y1, q.y);
        }
        f32 cut = y0 + (y1 - y0) * 0.15f, x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
        for (u32 v = 0; v < h->nverts; v++) { /* the foot: the lowest 15 % */
            const s16 *p = m->verts[v].pos;
            Vec3 q = m4_point(&wi->xf, v3(p[0] * ps, p[1] * ps, p[2] * ps));
            if (q.y > cut) continue;
            x0 = MIN(x0, q.x), x1 = MAX(x1, q.x), z0 = MIN(z0, q.z), z1 = MAX(z1, q.z);
        }
        f32 cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f, hx = (x1 - x0) * 0.35f, hz = (z1 - z0) * 0.35f, ht = y1 - y0;
        f32 px[5] = {cx, cx - hx, cx + hx, cx - hx, cx + hx}, pz[5] = {cz, cz - hz, cz - hz, cz + hz, cz + hz};
        f32 min_gap = 1e30f;
        int over_sea = 0;
        for (int k = 0; k < 5; k++) {
            GroundHit g;
            f32 gap = world_ground(w, px[k], pz[k], y0 + 1.0f, &g) ? y0 - g.y : 0.0f; /* (nothing under it: buried in something) */
            f32 th;
            int ter = world_terrain(w, px[k], pz[k], &th, NULL);
            if ((!ter || th < w->sea_level) && (!world_ground(w, px[k], pz[k], y0 + 1.0f, &g) || g.y < w->sea_level)) over_sea = 1; /* (boats) */
            min_gap = MIN(min_gap, gap);
        }
        Vec3 c = v3(cx, y0, cz), from = v3(cx + 0.7f * MAX(10.0f, wi->radius * 2.6f), y0 + 4.0f + ht * 0.6f, cz + 0.7f * MAX(10.0f, wi->radius * 2.6f));
        if (min_gap > 0.4f && !over_sea) add(WC_FLOAT, c, from, MIN(min_gap, 30.0f) * 3.0f, m->name);
        f32 th;
        if (ht < 12.0f && world_terrain(w, cx, cz, &th, NULL)) { /* small things half under the grass */
            f32 sunk = th - y0;
            if (sunk > MAX(1.2f, 0.35f * ht) && sunk < ht + 3.0f) add(WC_SUNK, c, from, sunk * 2.0f, m->name); /* (far under the terrain: a cave) */
        }
    }
}

/* ---- round 68: holes in the DRAWN ground vs the collision (BRW_CHECK_MESH=cx,cz,r[,lod]) ----
 * Every big drawn instance (terrain tiles, tunnels, buildings - not small props) in the area is cut into triangles and put in
 * buckets; on a grid (1.5 apart) a ray straight down finds the highest drawn triangle (both sides are drawn - no back-face culling) and world_ground finds the collision. A visible hole: the drawn top is well below every collision height
 * round it (you look down through the ground). A fall-through hole: standing on the drawn surface finds no floor under you. */
typedef struct { f32 ax, az, bx, bz, cx, cz, ay, by, cy; s8 roof; int inst; } MTri;
static MTri *g_mt;
static int g_nmt, *g_mb, *g_mbn, g_mgn;
static f32 g_mx0, g_mz0;
#define MCELL 6.0f
static int mesh_collect(const World *w, f32 cx, f32 cz, f32 R, int lod, int pass) {
    int n = 0;
    WorldInst planet; /* (the Ice Planet's ground is not an instance: portal_draw_planet draws it at planet_c) */
    memset(&planet, 0, sizeof planet);
    if (w->planet_m) {
        planet.model = w->planet_m, planet.lod = w->planet_lo, planet.pos = w->planet_c, planet.radius = w->planet_r;
        planet.xf = (Mat4){{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, w->planet_c.x, w->planet_c.y, w->planet_c.z, 1}};
    }
    for (int i = 0; i <= w->ninst; i++) {
        const WorldInst *wi = i < w->ninst ? &w->inst[i] : &planet;
        if (!wi->model) continue;
        const Model *m = lod && wi->lod && wi != &planet ? wi->lod : wi->model; /* (planet_lo: only drawn small, far away) */
        if (!m || wi->hidden || wi->radius < 25.0f || (m->h->flags & BRM_SKINNED)) continue;
        f32 dx = wi->pos.x - cx, dz = wi->pos.z - cz;
        if (dx * dx + dz * dz > (R + wi->radius) * (R + wi->radius)) continue;
        if (m->name && (strstr(m->name, "glass") || strstr(m->name, "sea") || strstr(m->name, "palm") || strstr(m->name, "pine") || strstr(m->name, "tree"))) continue;
        f32 ps = 1.0f / (f32)(1 << m->h->pos_frac);
        for (u32 t = 0; t + 2 < m->h->nidx; t += 3) {
            Vec3 q[3];
            for (int k = 0; k < 3; k++) {
                const s16 *pp = m->verts[m->idx[t + k]].pos;
                q[k] = m4_point(&wi->xf, v3(pp[0] * ps, pp[1] * ps, pp[2] * ps));
            }
            f32 ny = (q[1].z - q[0].z) * (q[2].x - q[0].x) - (q[1].x - q[0].x) * (q[2].z - q[0].z); /* (y of (b-a)x(c-a)) */
            if (fabsf(ny) < 1e-4f) continue; /* (vertical: a vertical ray never hits it) */
            f32 mnx = MIN(q[0].x, MIN(q[1].x, q[2].x)), mxx = MAX(q[0].x, MAX(q[1].x, q[2].x));
            f32 mnz = MIN(q[0].z, MIN(q[1].z, q[2].z)), mxz = MAX(q[0].z, MAX(q[1].z, q[2].z));
            if (mxx < cx - R || mnx > cx + R || mxz < cz - R || mnz > cz + R) continue;
            if (pass == 0) { n++; continue; }
            MTri *tr = &g_mt[n];
            tr->ax = q[0].x, tr->az = q[0].z, tr->ay = q[0].y, tr->bx = q[1].x, tr->bz = q[1].z, tr->by = q[1].y;
            tr->cx = q[2].x, tr->cz = q[2].z, tr->cy = q[2].y, tr->inst = i;
            tr->roof = m->name && (!strcmp(m->name, "building") || strstr(m->name, "dome") || strstr(m->name, "lava")); /* (house roofs, domes and
                                                    * the lava have no collision on purpose) */
            n++;
        }
    }
    return n;
}
static int g_mtop_inst, g_no_roofs;
static f32 mesh_top(f32 x, f32 z, f32 below) { /* highest drawn triangle under (x, below) at (x, z); -1e9: none */
    int gx = (int)((x - g_mx0) / MCELL), gz = (int)((z - g_mz0) / MCELL);
    if (gx < 0 || gz < 0 || gx >= g_mgn || gz >= g_mgn) return -1e9f;
    int b = gz * g_mgn + gx;
    f32 best = -1e9f;
    for (int k = g_mbn[b]; k < g_mbn[b + 1]; k++) {
        const MTri *t = &g_mt[g_mb[k]];
        if (t->roof && g_no_roofs) continue; /* (both sides count: the renderers draw without back-face culling) */
        f32 d = (t->bz - t->cz) * (t->ax - t->cx) + (t->cx - t->bx) * (t->az - t->cz);
        if (fabsf(d) < 1e-9f) continue;
        f32 l1 = ((t->bz - t->cz) * (x - t->cx) + (t->cx - t->bx) * (z - t->cz)) / d;
        f32 l2 = ((t->cz - t->az) * (x - t->cx) + (t->ax - t->cx) * (z - t->cz)) / d, l3 = 1.0f - l1 - l2;
        if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
        f32 y = l1 * t->ay + l2 * t->by + l3 * t->cy;
        if (y < below && y > best) best = y, g_mtop_inst = t->inst;
    }
    return best;
}
static void check_mesh(const World *w, const char *spec) {
    float cx = 0, cz = 0, R = 200, lodf = 0, stf = 1.5f;
    if (sscanf(spec, "%f,%f,%f,%f,%f", &cx, &cz, &R, &lodf, &stf) < 3) return;
    int lod = lodf > 0.5f;
    int n = mesh_collect(w, cx, cz, R, lod, 0);
    g_mt = (MTri *)malloc(sizeof(MTri) * (size_t)(n + 1));
    if (!g_mt) return;
    g_nmt = mesh_collect(w, cx, cz, R, lod, 1);
    g_mgn = (int)(2 * R / MCELL) + 2, g_mx0 = cx - R - MCELL, g_mz0 = cz - R - MCELL;
    int nb = g_mgn * g_mgn;
    g_mbn = (int *)calloc((size_t)nb + 1, sizeof(int));
    int *cnt = (int *)calloc((size_t)nb, sizeof(int));
    for (int pass = 0; pass < 2; pass++) { /* buckets: count, then fill */
        if (pass) {
            for (int b = 0; b < nb; b++) g_mbn[b + 1] = g_mbn[b] + cnt[b], cnt[b] = 0;
            g_mb = (int *)malloc(sizeof(int) * (size_t)(g_mbn[nb] + 1));
        }
        for (int i = 0; i < g_nmt; i++) {
            const MTri *t = &g_mt[i];
            int x0 = (int)((MIN(t->ax, MIN(t->bx, t->cx)) - g_mx0) / MCELL), x1 = (int)((MAX(t->ax, MAX(t->bx, t->cx)) - g_mx0) / MCELL);
            int z0 = (int)((MIN(t->az, MIN(t->bz, t->cz)) - g_mz0) / MCELL), z1 = (int)((MAX(t->az, MAX(t->bz, t->cz)) - g_mz0) / MCELL);
            for (int gz = MAX(z0, 0); gz <= MIN(z1, g_mgn - 1); gz++)
                for (int gx = MAX(x0, 0); gx <= MIN(x1, g_mgn - 1); gx++) {
                    int b = gz * g_mgn + gx;
                    if (pass) g_mb[g_mbn[b] + cnt[b]] = i;
                    cnt[b]++;
                }
        }
    }
    const char *dbg = plat_getenv("BRW_MESHDBG"); /* x,z[,from]: what is drawn / collides there (from: search down from this height -
                                                    * under Ice Planet) */
    float qx, qz, qy = 3000.0f;
    if (dbg && sscanf(dbg, "%f,%f,%f", &qx, &qz, &qy) >= 2)
        for (int k = -2; k <= 2; k++) {
            f32 x = qx + k * 1.5f;
            g_mtop_inst = -1;
            f32 r = mesh_top(x, qz, qy);
            GroundHit g, g2;
            int h1 = world_ground(w, x, qz, qy, &g), h2 = r > -1e8f && world_ground(w, x, qz, r + 3.0f, &g2);
            const WorldInst *wi = g_mtop_inst >= 0 && g_mtop_inst < w->ninst ? &w->inst[g_mtop_inst] : NULL;
            if (g_mtop_inst == w->ninst) LOG("meshdbg (the planet's own mesh)");
            LOG("meshdbg %.1f %.1f: drawn %.2f (%s r %.0f at %.0f %.0f %.0f), collision from sky %.2f, under drawn %.2f", x, qz, r,
                wi && wi->model->name ? wi->model->name : "-", wi ? wi->radius : 0, wi ? wi->pos.x : 0, wi ? wi->pos.y : 0, wi ? wi->pos.z : 0,
                h1 ? g.y : -999.0f, h2 ? g2.y : -999.0f);
        }
    const f32 ST = CLAMP(stf, 0.1f, 10.0f); /* (the grid step: 1.5, finer for thin cracks) */
    int N = (int)(2 * R / ST) + 1;
    f32 *ct = (f32 *)malloc(sizeof(f32) * (size_t)N * N), *rt = (f32 *)malloc(sizeof(f32) * (size_t)N * N),
        *rf = (f32 *)malloc(sizeof(f32) * (size_t)N * N); /* (rf: the drawn top without house roofs - for the falls) */
    for (int iz = 0; iz < N; iz++)
        for (int ix = 0; ix < N; ix++) {
            f32 x = cx - R + ix * ST, z = cz - R + iz * ST;
            GroundHit g;
            ct[iz * N + ix] = world_ground(w, x, z, 3000.0f, &g) ? g.y : -1e9f;
            rt[iz * N + ix] = mesh_top(x, z, 3000.0f);
            g_no_roofs = 1;
            rf[iz * N + ix] = mesh_top(x, z, 3000.0f);
            g_no_roofs = 0;
        }
    int see = 0, fall = 0;
    for (int iz = 2; iz < N - 2; iz++)
        for (int ix = 2; ix < N - 2; ix++) {
            f32 x = cx - R + ix * ST, z = cz - R + iz * ST;
            if ((x - cx) * (x - cx) + (z - cz) * (z - cz) > R * R) continue;
            f32 c = ct[iz * N + ix], r = rt[iz * N + ix], cmin = 1e9f, rmin = 1e9f;
            for (int dz = -2; dz <= 2; dz++)
                for (int dx = -2; dx <= 2; dx++) cmin = MIN(cmin, ct[(iz + dz) * N + ix + dx]), rmin = MIN(rmin, rf[(iz + dz) * N + ix + dx]);
            f32 land = MAX(c, r);
            if (land < w->sea_level + 0.5f) continue; /* (the sea) */
            if (c > -1e8f && cmin > w->sea_level && r < cmin - 1.5f) { /* you look down through the drawn ground */
                f32 depth = r > -1e8f ? c - r : 60.0f;
                add(WC_SEE, v3(x, c, z), v3(x - 18.0f, c + 16.0f, z - 18.0f), MIN(depth, 60.0f), lod ? "lod" : "");
                see++;
            }
            r = rf[iz * N + ix];
            if (!lod && r > -1e8f && r > w->sea_level + 0.5f) { /* stand on what is drawn: is there a floor? (not for the LOD models:
                                                                 * they are only seen from afar - the collision is the full one) */
                GroundHit g;
                int has = world_ground(w, x, z, r + 8.0f, &g); /* (+8: the drawn ground may lie a little under the collision -
                                                               * walking there you'd just stand a bit higher, not fall) */
                if (!has || g.y < rmin - 2.0f) {
                    f32 depth = has ? r - g.y : 60.0f;
                    add(WC_FALL, v3(x, r, z), v3(x - 18.0f, r + 16.0f, z - 18.0f), MIN(depth, 60.0f), lod ? "lod" : "");
                    fall++;
                }
            }
        }
    LOG("worldcheck mesh: %d drawn triangles round %.0f %.0f r %.0f%s, %d see-through points, %d fall-through points", g_nmt, cx, cz, R,
        lod ? " (lod)" : "", see, fall);
    free(ct), free(rt), free(rf), free(cnt), free(g_mbn), free(g_mb), free(g_mt);
    g_mt = NULL;
}

/* a camera that sees the spot: above the ground, nothing in between (8 directions, 3 distances, 2 heights) */
static Vec3 good_eye(const World *w, Vec3 t, Vec3 pref, f32 dist) {
    f32 a0 = atan2f(pref.z - t.z, pref.x - t.x);
    int why[3] = {0, 0, 0};
    for (int hi = 0; hi < 2; hi++)
        for (int di = 0; di < 3; di++)
            for (int k = 0; k < 8; k++) {
                f32 a = a0 + (k & 1 ? 1.0f : -1.0f) * (f32)((k + 1) / 2) * 0.785398f, dd = dist * (1.0f + 0.5f * di);
                Vec3 e = v3(t.x + cosf(a) * dd, t.y + dd * (hi ? 0.75f : 0.4f) + 2.0f, t.z + sinf(a) * dd);
                f32 th;
                if (world_terrain(w, e.x, e.z, &th, NULL) && th > e.y - 3.0f) { why[0]++; continue; }
                GroundHit g;
                if (world_ground(w, e.x, e.z, e.y + 40.0f, &g) && g.y > e.y - 2.5f) { why[1]++; continue; } /* (inside a building) */
                Vec3 tt = v3_add(t, v3(0, 1.0f, 0));
                f32 len = v3_len(v3_sub(tt, e));
                if (world_raycast(w, e, tt) * len < len - 4.0f) { why[2]++; continue; } /* (the last bit may be inside the problem itself) */
                return e;
            }
    LOG("worldcheck: no clear view of %.0f %.1f %.0f (terrain %d, inside %d, blocked %d)", t.x, t.y, t.z, why[0], why[1], why[2]);
    return v3(t.x, t.y + dist * 1.5f, t.z + 1.0f); /* (straight down from above) */
}

static int by_sev(const void *a, const void *b) {
    f32 d = ((const Spot *)b)->sev - ((const Spot *)a)->sev;
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

int worldcheck_scan(const World *w, const char *dir) {
    snprintf(g_dir, sizeof g_dir, "%s", dir);
    g_nraw = g_nspot = 0;
    if (!g_raw) g_raw = (Spot *)malloc(sizeof(Spot) * MAX_RAW);
    if (!g_spot) g_spot = (Spot *)malloc(sizeof(Spot) * MAX_SPOT);
    if (!g_raw || !g_spot) return -1;
    const char *mesh = plat_getenv("BRW_CHECK_MESH"); /* round 68: only the drawn-vs-collision holes in one area */
    if (mesh) check_mesh(w, mesh);
    else {
        check_roads(w);
        check_holes(w);
        check_objects(w);
    }
    qsort(g_raw, (size_t)g_nraw, sizeof(Spot), by_sev);
    for (int i = 0; i < g_nraw; i++) { /* the same problem along a stretch = one spot (the worst place in it) */
        int j = 0;
        for (; j < g_nspot; j++) {
            Vec3 d = v3_sub(g_spot[j].p, g_raw[i].p);
            if (g_spot[j].kind == g_raw[i].kind && d.x * d.x + d.z * d.z < 24.0f * 24.0f) break;
        }
        if (j < g_nspot) g_spot[j].count++;
        else if (g_nspot < MAX_SPOT) g_spot[g_nspot++] = g_raw[i];
    }
    int per[WC_KINDS] = {0};
    for (int i = 0; i < g_nspot; i++) per[g_spot[i].kind]++;
    char path[300];
    snprintf(path, sizeof path, "%s/report.txt", g_dir);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "Redbeard Racers - verdens-tjek: %d steder (%d fund)\n", g_nspot, g_nraw);
        for (int k = 0; k < WC_KINDS; k++) fprintf(f, "  %-32s %d\n", k_name[k], per[k]);
        fprintf(f, "\nnr  billede         slags                            x      y      z   styrke fund  model\n");
        for (int i = 0; i < g_nspot; i++)
            fprintf(f, "%3d %-15s %-32s %6.0f %6.1f %6.0f %6.1f %4d  %s\n", i + 1, i < TOUR_MAX ? "check_" : "-",
                    k_name[g_spot[i].kind], g_spot[i].p.x, g_spot[i].p.y, g_spot[i].p.z, g_spot[i].sev, g_spot[i].count, g_spot[i].what);
        fclose(f);
    }
    LOG("worldcheck: %d spots (%d hits): gap %d, buried %d, step %d, hole %d, float %d, sunk %d, see %d, fall %d -> %s", g_nspot, g_nraw,
        per[0], per[1], per[2], per[3], per[4], per[5], per[6], per[7], path);
    g_ntour = MIN(g_nspot, TOUR_MAX);
    for (int i = 0; i < g_ntour; i++) {
        Spot *s = &g_spot[i];
        f32 dist = s->kind <= WC_ROAD_STEP ? 26.0f : s->kind == WC_HOLE || s->kind >= WC_SEE ? 20.0f : MAX(12.0f, v3_len(v3_sub(s->from, s->p)) * 0.8f);
        s->from = good_eye(w, s->p, s->from, dist);
    }
    return g_nspot;
}

int worldcheck_tour(int frame, Vec3 *eye, Vec3 *target, char *path, int path_size) {
    const int START = 40, EACH = 3;
    if (frame < START) return 0;
    int k = (frame - START) / EACH;
    if (k >= g_ntour) return -1;
    *eye = g_spot[k].from;
    *target = v3_add(g_spot[k].p, v3(0, 1.0f, 0));
    if ((frame - START) % EACH != EACH - 1) return 0;
    snprintf(path, (size_t)path_size, "%s/check_%02d.tga", g_dir, k + 1);
    return 1;
}

/* ---- people and cars in the air / in the ground (sampled during a test run) ---- */
static struct { int n, bad; f32 worst; Vec3 at; } g_dyn[3];
static const char *k_dyn[3] = {"personer", "trafik", "parkerede biler"};

static void dyn_sample(int k, Vec3 p, const World *w) {
    GroundHit g;
    if (!world_ground(w, p.x, p.z, p.y + 2.0f, &g)) return;
    f32 off = p.y - g.y;
    g_dyn[k].n++;
    if (fabsf(off) > 0.35f) {
        g_dyn[k].bad++;
        if (fabsf(off) > fabsf(g_dyn[k].worst)) g_dyn[k].worst = off, g_dyn[k].at = p;
    }
}

void worldcheck_dynamic(const Play *p, int frame) {
    if (frame % 15 != 0) return;
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped *pd = &p->peds->p[i];
        if (pd->active && pd->state == PED_WALK && pd->a.on_ground && !pd->a.on_ladder && !pd->riding && !pd->held && !pd->a.sit)
            dyn_sample(0, pd->a.pos, p->w);
    }
    for (int i = 0; i < p->traffic->n; i++) {
        const TrafficCar *tc = &p->traffic->cars[i];
        if (tc->active && tc->boff.y < 0.05f && tc->skid_t <= 0 && tc->frozen_t <= 0) {
            dyn_sample(1, tc->pos, p->w);
            GroundHit g;
            if (TESTENV("BRW_PLACEDBG") && world_ground(p->w, tc->pos.x, tc->pos.z, tc->pos.y + 2.0f, &g) && fabsf(tc->pos.y - g.y) > 0.35f)
                LOG("placedbg car %d f%d at %.1f %.2f %.1f ground %.2f road %d ls %.1f dir %d blend %.2f", i, frame, tc->pos.x, tc->pos.y, tc->pos.z, g.y, tc->road, tc->ls, tc->dir, tc->bl_t);
        }
    }
    for (int i = 0; i < p->pl->nparked; i++) {
        Vec3 q = p->pl->parked[i].pos;
        if (p->pl->parked[i].heli != 2) dyn_sample(2, q, p->w);
    }
}

void worldcheck_dynamic_report(void) {
    for (int k = 0; k < 3; k++)
        LOG("placecheck %s: %d of %d samples off the ground by > 0.35 (worst %+.2f at %.0f %.1f %.0f)", k_dyn[k], g_dyn[k].bad, g_dyn[k].n,
            g_dyn[k].worst, g_dyn[k].at.x, g_dyn[k].at.y, g_dyn[k].at.z);
}
