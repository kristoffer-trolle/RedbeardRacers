#include "carvis.h"
#include "paintsign.h"

#include "../render/render.h"
#include "../platform/platform.h"
#include "../asset/meshbuild.h"

#include <stdlib.h>
#include <string.h>

/* the roads and the car park are drawn ~0.45 above the ground the cars stand on (collision): lift every car a little so
 * the wheels don't sink into the cobbles */
#define CAR_DRAW_LIFT 0.38f

static CarVis g_cars[MAX_CARVIS];
static int g_ncars;
static CarVis g_cust[CARVIS_NCUSTOM]; /* round 70: the built cars */
static int g_cust_on[CARVIS_NCUSTOM];

/* How each racer's car drives (x the standard). Sorted by who drives it in LEGO Racers (cars.txt: the driver):
 * fast and fragile = the rocket / space / racing cars: Rocket Racer (rr), Veronica Voltage (vv), Gypsy Moth's plane
 * (gm), the space racers ap / cc / nh and the alien (a); heavy and tough = the primitive and medieval ones: the
 * islanders King Kahuka (kk) and the chief (tc), the knights - Black Knight (bk), King (rk), Robin Hood (rh).
 * Everyone else (Redbeard's racer, the pirates, admirals, adventurers, Basil ...) is the standard. */
static const struct { const char *prefix; f32 speed, accel, hp; } k_class[] = {
    {"rr", 1.5f, 1.5f, 0.5f}, {"vv", 1.5f, 1.5f, 0.5f}, {"gm", 1.5f, 1.5f, 0.5f}, {"ap", 1.5f, 1.5f, 0.5f},
    {"cc", 1.5f, 1.5f, 0.5f}, {"nh", 1.5f, 1.5f, 0.5f}, {"a", 1.5f, 1.5f, 0.5f}, {"ip", 1.0f, 1.2f, 1.5f},
    {"kk", 0.7f, 1.0f, 1.5f}, {"tc", 0.7f, 1.0f, 1.5f}, {"bk", 0.7f, 1.0f, 1.5f}, {"rk", 0.7f, 1.0f, 1.5f}, {"rh", 0.7f, 1.0f, 1.5f},
};

static Arena *g_arena; /* (paint copies are made when first needed) */

/* a copy of a model with new vertex colours and no textures: the shading (baked light) is kept as brightness.
 * RC_BURNT: charcoal with soot speckles, RC_SILVER: polished steel, RC_PAINT: the colour rgb (car paint) */
enum { RC_BURNT, RC_SILVER, RC_PAINT };
static void tint(BrmVert *v, u32 n, int mode, u32 rgb) {
    int pr = (int)(rgb >> 16 & 255), pg = (int)(rgb >> 8 & 255), pb = (int)(rgb & 255);
    for (u32 i = 0; i < n; i++) {
        u32 l = (v[i].rgba[0] + v[i].rgba[1] + v[i].rgba[2]) / 3, sp = (i * 2654435761u);
        if (mode == RC_BURNT) {
            u32 k = 18 + (sp >> 28); /* a little speckle of soot and ash */
            v[i].rgba[0] = (u8)(k + 4), v[i].rgba[1] = (u8)k, v[i].rgba[2] = (u8)(k - 2);
        } else if (mode == RC_SILVER) {
            u32 c = 120 + l / 2 + (sp >> 29) * 6;
            v[i].rgba[0] = (u8)MIN(255u, c), v[i].rgba[1] = (u8)MIN(255u, c + 6), v[i].rgba[2] = (u8)MIN(255u, c + 18);
        } else { /* paint: the colour times the light (0.55..1.15), a faint speckle so it isn't flat */
            int k = 140 + (int)l / 2 + (int)(sp >> 29) * 3; /* /255 */
            v[i].rgba[0] = (u8)MIN(255, pr * k / 255 + 10), v[i].rgba[1] = (u8)MIN(255, pg * k / 255 + 10),
            v[i].rgba[2] = (u8)MIN(255, pb * k / 255 + 10);
        }
        v[i].rgba[3] = 255;
    }
}
#ifdef GEKKO /* its display lists lie in the arena too: a copy without room for them would be invisible */
#define LIST_ROOM(nidx, nparts) ((size_t)(nidx) * 6 + (size_t)(nparts) * 160 + 64)
#else
#define LIST_ROOM(nidx, nparts) ((size_t)64)
#endif
static Model *recolor(Arena *a, const Model *b, int mode, u32 rgb) {
    if (!a || !b) return NULL;
    size_t mark = arena_mark(a);
    if (mark + sizeof(Model) + (sizeof(BrmVert) * b->h->nverts) + (sizeof(BrmMat) + 4) * b->h->nmats + 96 + LIST_ROOM(b->h->nidx, b->h->nparts) > a->size) return NULL;
    Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
    BrmVert *v = (BrmVert *)arena_alloc(a, sizeof(BrmVert) * b->h->nverts, 32);
    BrmMat *mats = (BrmMat *)arena_alloc(a, sizeof(BrmMat) * b->h->nmats, 4);
    u32 *tex = (u32 *)arena_alloc(a, sizeof(u32) * b->h->nmats, 4);
    if (!m || !v || !mats || !tex) { arena_reset_to(a, mark); return NULL; }
    *m = *b;
    memcpy(v, b->verts, sizeof(BrmVert) * b->h->nverts);
    tint(v, b->h->nverts, mode, rgb);
    memcpy(mats, b->mats, sizeof(BrmMat) * b->h->nmats);
    for (int i = 0; i < b->h->nmats; i++) mats[i].flags &= ~MAT_TEXTURED;
    memset(tex, 0, sizeof(u32) * b->h->nmats);
    m->verts = v;
    m->mats = mats;
    m->tex = tex;
    m->gpu = NULL;
    r_model_upload(m, a);
    return m;
}

/* a copy of a body with one repeating picture all over it: laid on from the side each face looks to most (box mapping), upright and
 * never mirrored on the sides, read from behind on the top. One part, one texture - a single draw call. pre: turns the body */
#define ART_W 5.6f /* the picture's size on the car (64 x 32 cells) */
#define ART_H 2.8f
static Model *art_copy(Arena *a, const Model *b, const Mat4 *pre, u32 tex) {
    if (!a || !b || !tex) return NULL;
    u32 nv = b->h->nverts, ni = b->h->nidx, n = 0;
    size_t mark = arena_mark(a);
    Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
    BrmHeader *h = (BrmHeader *)arena_alloc(a, sizeof *h, 8);
    BrmMat *mat = (BrmMat *)arena_alloc(a, sizeof *mat, 4);
    BrmPart *pt = (BrmPart *)arena_alloc(a, sizeof *pt, 4);
    u32 *tx = (u32 *)arena_alloc(a, sizeof *tx, 4);
    u16 *ix = (u16 *)arena_alloc(a, sizeof(u16) * ni, 32);
    /* the work table: which copy of a vertex looks along +-x, y, +-z (5 ways; 0xffff: none yet) */
    u16 *map = (u16 *)malloc(sizeof(u16) * nv * 5);
    if (!m || !h || !mat || !pt || !tx || !ix || !map) goto fail;
    memset(map, 0xff, sizeof(u16) * nv * 5);
    f32 ps = 1.0f / (f32)(1 << b->h->pos_frac);
#define ART_P(i) (pre ? m4_point(pre, v3(b->verts[i].pos[0] * ps, b->verts[i].pos[1] * ps, b->verts[i].pos[2] * ps)) \
                      : v3(b->verts[i].pos[0] * ps, b->verts[i].pos[1] * ps, b->verts[i].pos[2] * ps))
    u32 t = 0;
    for (int p = 0; p < b->h->nparts; p++)
        for (u32 i = b->parts[p].first; i + 2 < b->parts[p].first + b->parts[p].count; i += 3, t += 3) {
            Vec3 q0 = ART_P(b->idx[i]), nn = v3_cross(v3_sub(ART_P(b->idx[i + 1]), q0), v3_sub(ART_P(b->idx[i + 2]), q0));
            f32 ax = fabsf(nn.x), ay = fabsf(nn.y), az = fabsf(nn.z);
            int d = ay >= ax && ay >= az ? 0 : az >= ax ? (nn.z > 0 ? 1 : 2) : nn.x > 0 ? 3 : 4;
            for (int k = 0; k < 3; k++) {
                u16 *e = &map[(u32)b->idx[i + k] * 5 + d];
                if (*e == 0xffff) *e = (u16)n++;
                ix[t + k] = *e;
            }
        }
    BrmVert *v = n < 0xffff && arena_mark(a) + sizeof(BrmVert) * n + 32 + LIST_ROOM(t, 1) <= a->size ? (BrmVert *)arena_alloc(a, sizeof(BrmVert) * n, 32) : NULL;
    if (!v) goto fail;
    const int UF = 10;
    for (u32 i = 0; i < nv; i++)
        for (int d = 0; d < 5; d++) {
            u16 e = map[i * 5 + d];
            if (e == 0xffff) continue;
            Vec3 q = ART_P(i);
            f32 uu = d == 0 || d == 4 ? q.z : d == 1 ? q.x : d == 2 ? -q.x : -q.z, vv = d == 0 ? -q.x : -q.y;
            u32 l = (b->verts[i].rgba[0] + b->verts[i].rgba[1] + b->verts[i].rgba[2]) / 3;
            u8 c = (u8)MIN(255u, 150 + l / 2);
            v[e] = b->verts[i];
            v[e].uv[0] = (s16)CLAMP(uu / ART_W * (1 << UF), -32000.0f, 32000.0f), v[e].uv[1] = (s16)CLAMP(vv / ART_H * (1 << UF), -32000.0f, 32000.0f);
            v[e].rgba[0] = v[e].rgba[1] = v[e].rgba[2] = c, v[e].rgba[3] = 255;
        }
#undef ART_P
    *m = *b, *h = *b->h, *mat = b->mats[0];
    h->nverts = n, h->nidx = t, h->nparts = h->nmats = 1, h->uv_frac = (s8)UF;
    snprintf(mat->tex, sizeof mat->tex, "own paint");
    mat->rgba[0] = mat->rgba[1] = mat->rgba[2] = mat->rgba[3] = 255, mat->flags = MAT_TEXTURED;
    *pt = b->parts[0], pt->mat = 0, pt->first = 0, pt->count = t;
    *tx = tex;
    m->h = h, m->mats = mat, m->parts = pt, m->verts = v, m->idx = ix, m->tex = tx, m->gpu = NULL;
    free(map);
    r_model_upload(m, a);
    return m;
fail:
    free(map);
    arena_reset_to(a, mark);
    return NULL;
}

/* the paint shop's colours (index 1..); 0 = the car's own look */
const u32 k_car_paint[CAR_PAINTS] = {0, 0x2a9a3a, 0xc8241c, 0x1f5fd0, 0xf2cd37, 0x262626, 0xf0f0f0,
                                     0xff78b8, 0xff7a14, 0x8a38d0, 0x14bcb4, 0x9ade1c, 0x74c8ff, 0x7c4822};
static struct { int vis, paint; Model *m; u32 seen; } g_paint[16]; /* painted bodies made so far (bounded: ~20 KB each); seen: the last frame that asked for it */
static int g_npaint;
static u32 g_frame;
#if defined(GEKKO) || defined(__3DS__)
#define OWN_COLOURS 2
#define OWN_ARTS 1
#else
#define OWN_COLOURS 4
#define OWN_ARTS 2
#endif
#define PAINT_REST 4 /* not asked for in so many frames: the graphics chip is done with it too */

/* no room for one more: a painted copy of the same car that is not in sight gets the new colour (or picture) where it lies */
static Model *repaint(const CarVis *cv, int vis, int paint) {
    int b = -1;
    for (int i = 0; i < g_npaint; i++)
        if (g_paint[i].vis == vis && !CAR_IS_ART(g_paint[i].paint) == !CAR_IS_ART(paint) && g_frame - g_paint[i].seen >= PAINT_REST && (b < 0 || g_paint[i].seen < g_paint[b].seen)) b = i;
    if (b < 0) return NULL;
    Model *m = g_paint[b].m;
    if (CAR_IS_ART(paint)) ((u32 *)m->tex)[0] = paintsign_car_tex(paint - CAR_ART);
    else memcpy((BrmVert *)m->verts, cv->body->verts, sizeof(BrmVert) * m->h->nverts), tint((BrmVert *)m->verts, m->h->nverts, RC_PAINT, k_car_paint[paint]);
    r_model_refresh(m);
    g_paint[b].paint = paint, g_paint[b].seen = g_frame;
    return m;
}

Model *carvis_paint_body(int vis, int paint) {
    CarVis *cv = carvis_get(vis);
    if (!cv) return NULL;
    if ((paint <= 0 || paint >= CAR_PAINTS) && !CAR_IS_ART(paint)) return cv->body;
    for (int i = 0; i < g_npaint; i++)
        if (g_paint[i].vis == vis && g_paint[i].paint == paint) { g_paint[i].seen = g_frame; return g_paint[i].m; }
    int same = 0; /* a car with an arena of its own: so many colours and pictures there at a time, so neither takes the other's room */
    for (int i = 0; i < g_npaint; i++) same += g_paint[i].vis == vis && !CAR_IS_ART(g_paint[i].paint) == !CAR_IS_ART(paint);
    int full = g_npaint >= (int)(sizeof g_paint / sizeof *g_paint) || (cv->own && same >= (CAR_IS_ART(paint) ? OWN_ARTS : OWN_COLOURS));
    Model *again = full ? repaint(cv, vis, paint) : NULL;
    if (full) return again ? again : cv->body; /* (all of them in sight: unpainted) */
    Arena *ar = cv->own ? cv->own : g_arena;
    Model *m = CAR_IS_ART(paint) ? art_copy(ar, cv->body, cv->has_pre ? &cv->pre : NULL, paintsign_car_tex(paint - CAR_ART)) : recolor(ar, cv->body, RC_PAINT, k_car_paint[paint]);
    if (!m) m = again = repaint(cv, vis, paint);
    if (!m || again) return m ? m : cv->body;
    if (CAR_IS_ART(paint)) LOG("carvis: own paint %d on %s: %u verts (its body %u)", paint - CAR_ART, cv->prefix, (unsigned)m->h->nverts, (unsigned)cv->body->h->nverts);
    g_paint[g_npaint].vis = vis, g_paint[g_npaint].paint = paint, g_paint[g_npaint].m = m, g_paint[g_npaint].seen = g_frame;
    g_npaint++;
    return m;
}

Model *carvis_flash_body(int vis) {
    CarVis *cv = carvis_get(vis);
    if (!cv || !cv->body) return NULL;
    if (!cv->flash) cv->flash = recolor(cv->own ? cv->own : g_arena, cv->body, RC_PAINT, 0xFFFFFF);
    return cv->flash ? cv->flash : cv->body;
}

Model *carvis_metal_driver(int vis) {
    if (vis >= CARVIS_CUSTOM) return carvis_metal_driver(carvis_find("cr")); /* (a built car: Redbeard's own driver model) */
    CarVis *cv = carvis_get(vis);
    if (!cv || !cv->driver) return NULL;
    if (!cv->metal_driver) cv->metal_driver = recolor(g_arena, cv->driver, RC_SILVER, 0);
    return cv->metal_driver;
}

static Skeleton *skel_next_to(Arena *a, const char *root, const char *brm) {
    char sp[128];
    snprintf(sp, sizeof sp, "%.*s.brs", (int)strlen(brm) - 4, brm);
    return skel_load(a, root, sp);
}

static void bind_bones(const Skeleton *s, Mat4 *out) {
    static BonePose pose[MAX_BONES];
    int clip = skel_find_clip(s, "default");
    skel_sample(s, clip, 0.0f, pose);
    skel_world(s, pose, out);
}

/* Round 55: the Ice Planet buggy from LEGO Racers' Ice Planet track (racec1r3/ipp_itl: four barrel wheels, a seat, a saw in
 * front) made a car, "ip", driven by Commander Cold (cc's driver). It lies turned 45 degrees in its file (the saw towards +x -z):
 * turned so the saw points along +x (forwards), scaled to a car's length, its lowest point on the ground, the driver in its seat.
 * The barrels are part of the body (they don't roll). */
static void add_ice_buggy(Arena *a, const char *root) {
    int cc = carvis_find("cc");
    if (g_ncars >= MAX_CARVIS || cc < 0) return;
    Model *m = model_load(a, root, "gamedata/racec1r3/ipp_itl.brm");
    if (!m) return;
    CarVis *cv = &g_cars[g_ncars];
    memset(cv, 0, sizeof *cv);
    strcpy(cv->prefix, "ip");
    /* The file has the buggy as it stood on the track: turned 45 deg and tipped 22 deg (nose down). Its true axes come from
     * the four rollers (material iptune: 8 octagon end caps -> the axle direction S, the roller centres -> forward F, the
     * centres' plane -> up U; measured once with a script, the saw end is the front): */
    static const f32 F[3] = {0.63015f, -0.36221f, -0.68681f}, U[3] = {0.32556f, 0.92628f, -0.18979f},
                     S[3] = {0.70492f, -0.10400f, 0.70162f};
    f32 ps = 1.0f / (f32)(1 << m->h->pos_frac);
#define IP_ROT(x, y, z) v3(F[0] * (x) + F[1] * (y) + F[2] * (z), U[0] * (x) + U[1] * (y) + U[2] * (z), S[0] * (x) + S[1] * (y) + S[2] * (z))
    Vec3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f), slo = lo, shi = hi;
    for (u32 v = 0; v < m->h->nverts; v++) {
        f32 x = m->verts[v].pos[0] * ps, y = m->verts[v].pos[1] * ps, z = m->verts[v].pos[2] * ps;
        Vec3 q = IP_ROT(x, y, z);
        lo = v3(MIN(lo.x, q.x), MIN(lo.y, q.y), MIN(lo.z, q.z)), hi = v3(MAX(hi.x, q.x), MAX(hi.y, q.y), MAX(hi.z, q.z));
    }
    for (int p = 0; p < m->h->nparts; p++) { /* the seat (its material's texture is the seat's) */
        const BrmPart *pt = &m->parts[p];
        if (!strstr(m->mats[pt->mat].tex, "ipp_seat")) continue;
        for (u32 i = pt->first; i < pt->first + pt->count; i++) {
            const BrmVert *vv = &m->verts[m->idx[i]];
            f32 x = vv->pos[0] * ps, y = vv->pos[1] * ps, z = vv->pos[2] * ps;
            Vec3 q = IP_ROT(x, y, z);
            slo = v3(MIN(slo.x, q.x), MIN(slo.y, q.y), MIN(slo.z, q.z)), shi = v3(MAX(shi.x, q.x), MAX(shi.y, q.y), MAX(shi.z, q.z));
        }
    }
#undef IP_ROT
    f32 s = 10.5f / MAX(hi.x - lo.x, 1.0f), cx = (lo.x + hi.x) * 0.5f, cz = (lo.z + hi.z) * 0.5f;
    Mat4 rs = {{F[0] * s, U[0] * s, S[0] * s, 0, F[1] * s, U[1] * s, S[1] * s, 0, F[2] * s, U[2] * s, S[2] * s, 0,
                -cx * s, -lo.y * s, -cz * s, 1}}; /* (column-major: column j = (F[j], U[j], S[j])) */
    cv->pre = rs, cv->has_pre = 1;
    { /* where the blade is (sawcar.c) */
        Vec3 a0 = v3(1e9f, 1e9f, 1e9f), a1 = v3(-1e9f, -1e9f, -1e9f);
        for (int p = 0; p < m->h->nparts; p++) {
            const BrmPart *pt = &m->parts[p];
            if (!strstr(m->mats[pt->mat].tex, "ippsaw")) continue;
            for (u32 i = pt->first; i < pt->first + pt->count; i++) {
                const BrmVert *vv = &m->verts[m->idx[i]];
                Vec3 q = m4_point(&rs, v3(vv->pos[0] * ps, vv->pos[1] * ps, vv->pos[2] * ps));
                a0 = v3(MIN(a0.x, q.x), MIN(a0.y, q.y), MIN(a0.z, q.z)), a1 = v3(MAX(a1.x, q.x), MAX(a1.y, q.y), MAX(a1.z, q.z));
            }
        }
        if (a0.x < a1.x) cv->saw_c = v3_scale(v3_add(a0, a1), 0.5f), cv->saw_r = 0.5f * MAX(a1.x - a0.x, a1.y - a0.y);
        LOG("carvis: ice buggy's saw at %.1f %.1f %.1f, size %.1f %.1f %.1f", cv->saw_c.x, cv->saw_c.y, cv->saw_c.z, a1.x - a0.x, a1.y - a0.y, a1.z - a0.z);
    }
    cv->body = m;
    { /* round 55d: the prop was only modelled from the track's side - the body drawn from both sides (the blue panel behind
       * the seat was missing from behind), and the four rollers (half their mantles were missing, and they could not turn)
       * left out of it and built whole: an 8-sided cylinder, ends iptune, mantle iptuntr, in the prop's own colours */
        u32 cc[2][4] = {{0}}; /* (summed colours: iptune, iptuntr) */
        int nidx = 0;
        for (int p = 0; p < m->h->nparts; p++) {
            const char *tx = m->mats[m->parts[p].mat].tex;
            int rl = strstr(tx, "iptuntr") ? 1 : strstr(tx, "iptune") ? 0 : -1;
            if (rl < 0) { nidx += (int)m->parts[p].count * 2; continue; }
            for (u32 i = m->parts[p].first; i < m->parts[p].first + m->parts[p].count; i++) {
                const BrmVert *vv = &m->verts[m->idx[i]];
                for (int k = 0; k < 3; k++) cc[rl][k] += vv->rgba[k];
                cc[rl][3]++;
            }
        }
        Model *bm = (Model *)arena_alloc(a, sizeof *bm, 8);
        BrmHeader *h = (BrmHeader *)arena_alloc(a, sizeof *h, 8);
        BrmPart *pt = (BrmPart *)arena_alloc(a, sizeof(BrmPart) * m->h->nparts, 4);
        u16 *ix = (u16 *)arena_alloc(a, sizeof(u16) * (size_t)(nidx + 8), 32);
        if (bm && h && pt && ix) {
            *bm = *m;
            *h = *m->h;
            u32 n = 0;
            for (int p = 0; p < m->h->nparts; p++) {
                pt[p] = m->parts[p];
                const char *tx = m->mats[m->parts[p].mat].tex;
                pt[p].first = n;
                if (strstr(tx, "iptun")) { pt[p].count = 0; continue; }
                for (u32 i = m->parts[p].first; i < m->parts[p].first + m->parts[p].count; i += 3) {
                    ix[n++] = m->idx[i], ix[n++] = m->idx[i + 1], ix[n++] = m->idx[i + 2];
                    ix[n++] = m->idx[i], ix[n++] = m->idx[i + 2], ix[n++] = m->idx[i + 1]; /* (the back side) */
                }
                pt[p].count = n - pt[p].first;
            }
            h->nidx = n;
            bm->h = h, bm->parts = pt, bm->idx = ix, bm->gpu = NULL, bm->tex = m->tex;
            r_model_upload(bm, a);
            cv->body = bm;
        }
        /* the rollers (the prop's units): centres from the 8 end caps, radius 3.52, length 6.06 */
        static const f32 RC[4][3] = {{-1.185f, -1.535f, 8.805f}, {-9.155f, -0.365f, 0.885f}, {-4.555f, -2.995f, -4.06f}, {3.415f, -4.165f, 3.86f}};
        const f32 RR = 3.52f * s, HL = 3.03f * s;
        u32 col[2];
        for (int k = 0; k < 2; k++) {
            u32 nn = cc[k][3] ? cc[k][3] : 1;
            col[k] = cc[k][3] ? (cc[k][0] / nn) << 16 | (cc[k][1] / nn) << 8 | (cc[k][2] / nn) : (k ? 0x6b5a2a : 0x3c1f3c);
        }
        MeshBuilder mb;
        if (mb_begin(&mb, a, RR + HL + 1.0f)) {
            enum { SIDES = 8 };
            for (int e = 0; e < 2; e++) { /* the two ends: octagons (both sides drawn) */
                mb_texture(&mb, texcache_get("gamedata/racec1r3/iptune.brt"));
                f32 z = e ? HL : -HL;
                for (int k = 0; k < SIDES; k++) {
                    f32 a0 = 6.2831853f * k / SIDES, a1 = 6.2831853f * (k + 1) / SIDES;
                    Vec3 q[4] = {v3(0, 0, z), v3(cosf(a0) * RR, sinf(a0) * RR, z), v3(cosf(a1) * RR, sinf(a1) * RR, z), v3(0, 0, z)};
                    f32 uv[8] = {0.5f, 0.5f, 0.5f + 0.5f * cosf(a0), 0.5f + 0.5f * sinf(a0), 0.5f + 0.5f * cosf(a1), 0.5f + 0.5f * sinf(a1), 0.5f, 0.5f};
                    u32 c4[4] = {col[0], col[0], col[0], col[0]};
                    mb_quad4(&mb, q, uv, c4);
                    Vec3 q2[4] = {q[3], q[2], q[1], q[0]};
                    f32 u2[8] = {uv[6], uv[7], uv[4], uv[5], uv[2], uv[3], uv[0], uv[1]};
                    mb_quad4(&mb, q2, u2, c4);
                }
            }
            mb_texture(&mb, texcache_get("gamedata/racec1r3/iptuntr.brt"));
            for (int k = 0; k < SIDES; k++) { /* the mantle (shaded a little round it) */
                f32 a0 = 6.2831853f * k / SIDES, a1 = 6.2831853f * (k + 1) / SIDES;
                Vec3 q[4] = {v3(cosf(a0) * RR, sinf(a0) * RR, -HL), v3(cosf(a0) * RR, sinf(a0) * RR, HL), v3(cosf(a1) * RR, sinf(a1) * RR, HL), v3(cosf(a1) * RR, sinf(a1) * RR, -HL)};
                f32 uv[8] = {0, 0, 0, 1, 1, 1, 1, 0};
                f32 sh = 0.8f + 0.2f * sinf((a0 + a1) * 0.5f);
                u32 cl = (u32)(((col[1] >> 16) & 255) * sh) << 16 | (u32)(((col[1] >> 8) & 255) * sh) << 8 | (u32)((col[1] & 255) * sh);
                u32 c4[4] = {cl, cl, cl, cl};
                mb_quad4(&mb, q, uv, c4);
                Vec3 q2[4] = {q[3], q[2], q[1], q[0]};
                mb_quad4(&mb, q2, uv, c4);
            }
            cv->roller = mb_finish(&mb, "ice buggy roller");
            for (int r = 0; r < 4; r++) cv->roller_c[r] = m4_point(&rs, v3(RC[r][0], RC[r][1], RC[r][2]));
            cv->nroller = cv->roller ? 4 : 0;
        }
    }
    const CarVis *dc = &g_cars[cc];
    cv->driver = dc->driver, cv->driver_skel = dc->driver_skel;
    memcpy(cv->driver_bones, dc->driver_bones, sizeof cv->driver_bones);
    if (slo.x <= shi.x) cv->mount = v3(((slo.x + shi.x) * 0.5f - cx) * s, (slo.y - lo.y) * s + 0.2f, ((slo.z + shi.z) * 0.5f - cz) * s);
    else cv->mount = v3(-1.5f, 1.5f, 0);
    cv->radius = cv->nroller ? 3.52f * s : 1.2f; /* (the rollers' radius: how fast they turn) */
    cv->lift = 0;
    cv->k_speed = 1.0f, cv->k_accel = 1.2f, cv->k_hp = 1.5f;
    cv->burnt = recolor(a, cv->body, RC_BURNT, 0);
    LOG("carvis: ice buggy 'ip' %.1f long, seat %.1f %.1f %.1f", (hi.x - lo.x) * s, cv->mount.x, cv->mount.y, cv->mount.z);
    g_ncars++;
}

int carvis_load_all(Arena *a, const char *root) {
    char path[256];
    snprintf(path, sizeof path, "%s/cars.txt", root);
    size_t mark = arena_mark(a), size = 0;
    char *txt = (char *)arena_load_file(a, path, &size);
    if (!txt) return 0;
    /* copy the text out: model loading below reuses the arena */
    static char buf[4096];
    size_t n = MIN(size, sizeof buf - 1);
    memcpy(buf, txt, n);
    buf[n] = 0;
    arena_reset_to(a, mark);
    g_ncars = 0;
    g_arena = a;
    g_npaint = 0;
    for (char *line = strtok(buf, "\r\n"); line && g_ncars < MAX_CARVIS; line = strtok(NULL, "\r\n")) {
        char prefix[8], driver[96];
        float mx, my, mz, r, wp[12] = {0};
        int got = sscanf(line, "%7s %f %f %f %f %95s %f %f %f %f %f %f %f %f %f %f %f %f", prefix, &mx, &my, &mz,
                         &r, driver, &wp[0], &wp[1], &wp[2], &wp[3], &wp[4], &wp[5], &wp[6], &wp[7], &wp[8], &wp[9],
                         &wp[10], &wp[11]);
        if (got < 6) continue;
        CarVis *cv = &g_cars[g_ncars];
        memset(cv, 0, sizeof *cv);
        strcpy(cv->prefix, prefix);
        char mp[96];
        snprintf(mp, sizeof mp, "gamedata/common/%scm.brm", prefix);
        cv->body = model_load(a, root, mp);
        if (!cv->body) continue;
        snprintf(mp, sizeof mp, "gamedata/common/%sjmw.brm", prefix);
        cv->wheels = model_load(a, root, mp);
        if (cv->wheels) cv->wheel_skel = skel_next_to(a, root, mp);
        if (strcmp(driver, "-")) {
            cv->driver = model_load(a, root, driver);
            if (cv->driver) cv->driver_skel = skel_next_to(a, root, driver);
        }
        cv->mount = v3(mx, my, mz);
        cv->k_speed = cv->k_accel = cv->k_hp = 1.0f;
        for (int k = 0; k < (int)(sizeof k_class / sizeof *k_class); k++)
            if (!strcmp(k_class[k].prefix, prefix)) cv->k_speed = k_class[k].speed, cv->k_accel = k_class[k].accel, cv->k_hp = k_class[k].hp;
        cv->radius = r;
        if (cv->wheel_skel) {
            bind_bones(cv->wheel_skel, cv->wheel_bones);
            /* Each wheel bone carries a whole axle (both wheels). On nine cars (a, bh, cc,
             * gb, nh, ph, rh, rk, tc) that axle sits ~4 units off to one side: centre every
             * axle on the car's centre line. Nothing is mirrored or moved otherwise. */
            f32 wps = 1.0f / (f32)(1 << cv->wheels->h->pos_frac);
            for (int b = 1; b < cv->wheel_skel->nbones; b++) {
                Mat4 *m = &cv->wheel_bones[b];
                f32 zmin = 1e9f, zmax = -1e9f;
                for (u32 v = 0; v < cv->wheels->h->nverts; v++) {
                    const BrmVert *wv = &cv->wheels->verts[v];
                    if (wv->bone != b) continue;
                    Vec3 q = m4_point(m, v3(wv->pos[0] * wps, wv->pos[1] * wps, wv->pos[2] * wps));
                    zmin = MIN(zmin, q.z);
                    zmax = MAX(zmax, q.z);
                }
                if (zmax >= zmin) m->m[14] -= (zmin + zmax) * 0.5f;
                Vec3 lo = v3(1e9f, 1e9f, 1e9f), hi = v3(-1e9f, -1e9f, -1e9f); /* the axle's centre (for turning the wheels) */
                for (u32 v = 0; v < cv->wheels->h->nverts; v++) {
                    const BrmVert *wv = &cv->wheels->verts[v];
                    if (wv->bone != b) continue;
                    Vec3 q = m4_point(m, v3(wv->pos[0] * wps, wv->pos[1] * wps, wv->pos[2] * wps));
                    lo = v3(MIN(lo.x, q.x), MIN(lo.y, q.y), MIN(lo.z, q.z));
                    hi = v3(MAX(hi.x, q.x), MAX(hi.y, q.y), MAX(hi.z, q.z));
                }
                cv->axle_c[b] = lo.x <= hi.x ? v3_scale(v3_add(lo, hi), 0.5f) : v3(m->m[12], m->m[13], m->m[14]);
            }
        }
        if (cv->driver_skel) bind_bones(cv->driver_skel, cv->driver_bones);
        cv->burnt = recolor(a, cv->body, RC_BURNT, 0); /* burnt-out copy (wrecks) */
        /* stand on the wheels: lowest wheel vertex at y = 0 (body if there are no wheels) */
        if (cv->wheels)
            cv->lift = -model_min_y(cv->wheels, cv->wheel_skel ? (const void *)cv->wheel_bones : NULL,
                                    cv->wheel_skel ? cv->wheel_skel->nbones : 0);
        else
            cv->lift = -model_min_y(cv->body, NULL, 0);
        g_ncars++;
    }
    add_ice_buggy(a, root);
    return g_ncars;
}

int carvis_count(void) { return g_ncars; }
CarVis *carvis_get(int i) {
    if (i >= CARVIS_CUSTOM && i < CARVIS_CUSTOM + CARVIS_NCUSTOM) return g_cust_on[i - CARVIS_CUSTOM] ? &g_cust[i - CARVIS_CUSTOM] : NULL;
    return (i >= 0 && i < g_ncars) ? &g_cars[i] : NULL;
}

int carvis_find(const char *prefix) {
    for (int i = 0; i < g_ncars; i++)
        if (!strcmp(g_cars[i].prefix, prefix)) return i;
    for (int i = 0; i < CARVIS_NCUSTOM; i++)
        if (g_cust_on[i] && !strcmp(g_cust[i].prefix, prefix)) return CARVIS_CUSTOM + i;
    return -1;
}

/* round 70: the built cars. Every copy made of the old body (paint, white flash, burnt) is let go: they lived in the slot's arena,
 * which the car builder reuses */
#define MAX_GLASS 24
static struct { const Model *m; Mat4 at; } g_glass[MAX_GLASS];
static int g_nglass, g_glass_wait;
static void glass_one(const Model *m, const Mat4 *at) {
    r_model_alpha(120);
    r_draw_model(m, at);
    r_model_alpha(255);
}
void carvis_glass_begin(void) { g_glass_wait = 1, g_nglass = 0, g_frame++; }
void carvis_glass_draw(void) {
    for (int i = 0; i < g_nglass; i++) glass_one(g_glass[i].m, &g_glass[i].at);
    g_glass_wait = g_nglass = 0;
}
void carvis_custom_glass(int slot, Model *glass, const Vec3 *lamp, int nlamp) {
    if (slot < 0 || slot >= CARVIS_NCUSTOM || !g_cust_on[slot]) return;
    CarVis *cv = &g_cust[slot];
    cv->glass = glass, cv->nlamp = MIN(nlamp, CARVIS_LAMPS);
    for (int i = 0; i < cv->nlamp; i++) cv->lamp[i] = lamp[i];
}
void carvis_custom_clear(int slot) {
    if (slot < 0 || slot >= CARVIS_NCUSTOM || !g_cust_on[slot]) return;
    CarVis *cv = &g_cust[slot];
    int vis = CARVIS_CUSTOM + slot, n = 0;
    for (int i = 0; i < g_npaint; i++) {
        if (g_paint[i].vis == vis) { r_model_release(g_paint[i].m); continue; }
        g_paint[n++] = g_paint[i];
    }
    g_npaint = n;
    r_model_release(cv->flash), r_model_release(cv->burnt), r_model_release(cv->body), r_model_release(cv->glass);
    cv->glass = NULL, cv->nlamp = 0;
    g_nglass = 0; /* (none waiting to be drawn from its arena) */
    g_cust_on[slot] = 0;
}

/* the car whose wheels, seat and lift a built car borrows: LEGO Racers' standard chassis (most racers' cars are built on it, "a" is
 * one of them) - plain black wheels under the builder's black plate (DACHAS0); the driver is always Redbeard */
const char *carvis_custom_base(void) { return "a"; }

/* 14-12: a car of bricks with its own name and class (the police car: "po"); same as a built car otherwise */
int carvis_custom_named(int slot, Model *body, Arena *a, const char *prefix, f32 speed, f32 accel, f32 hp) {
    int vis = carvis_custom_set(slot, body, a);
    if (vis < 0) return -1;
    CarVis *cv = &g_cust[slot];
    snprintf(cv->prefix, sizeof cv->prefix, "%s", prefix);
    cv->k_speed = speed, cv->k_accel = accel, cv->k_hp = hp;
    return vis;
}

int carvis_custom_set(int slot, Model *body, Arena *a) {
    int base = carvis_find(carvis_custom_base()), cr = carvis_find("cr");
    if (slot < 0 || slot >= CARVIS_NCUSTOM || !body || base < 0 || cr < 0) return -1;
    carvis_custom_clear(slot);
    CarVis *cv = &g_cust[slot];
    *cv = g_cars[base]; /* the standard chassis' wheels, seat and lift */
    cv->driver = g_cars[cr].driver, cv->driver_skel = g_cars[cr].driver_skel; /* Redbeard drives */
    memcpy(cv->driver_bones, g_cars[cr].driver_bones, sizeof cv->driver_bones);
    snprintf(cv->prefix, sizeof cv->prefix, "u%d", slot);
    cv->body = body;
    cv->flash = NULL, cv->metal_driver = g_cars[cr].metal_driver;
    cv->own = a;
    cv->k_speed = cv->k_accel = 1.0f, cv->k_hp = 2.0f; /* (14-12: a car he built himself has double health; the police car sets its own) */
    cv->burnt = recolor(a, body, RC_BURNT, 0);
    g_cust_on[slot] = 1;
    return CARVIS_CUSTOM + slot;
}

/* 22-12: the wheel sets a built car can have (the ripped racers with a look of their own: the standard chassis' racers all share "a"'s).
 * Saved as the index - only add to the end. */
static const char *const k_wheel_cars[] = {"a", "cr", "bb", "kk", "rr", "bvb", "jt", "gm", "vv"};
#define NWHEEL_CARS ((int)(sizeof k_wheel_cars / sizeof *k_wheel_cars))
static struct { int done, ok; Mat4 bones[MAX_BONES]; Vec3 axle_c[MAX_BONES]; f32 lift, radius; } g_wfit[NWHEEL_CARS];
int carvis_nwheels(void) { return NWHEEL_CARS; }
const char *carvis_wheel_car(int w) { return k_wheel_cars[w >= 0 && w < NWHEEL_CARS ? w : 0]; }
static int axles_of(const CarVis *cv, int *b, int cap) { /* the bones that carry wheels, front (biggest x) first */
    int n = 0;
    if (!cv->wheels || !cv->wheel_skel) return 0;
    for (int k = 1; k < cv->wheel_skel->nbones && n < cap; k++) {
        int used = 0;
        for (u32 v = 0; v < cv->wheels->h->nverts && !used; v++) used = cv->wheels->verts[v].bone == k;
        if (used) b[n++] = k;
    }
    for (int i = 1; i < n; i++) /* (sorted by x, front first) */
        for (int j = i; j > 0 && cv->axle_c[b[j]].x > cv->axle_c[b[j - 1]].x; j--) { int t = b[j]; b[j] = b[j - 1], b[j - 1] = t; }
    return n;
}
static int wheel_fit(int w) { /* set w moved onto the standard axles, once */
    if (w < 0 || w >= NWHEEL_CARS) return 0;
    if (g_wfit[w].done) return g_wfit[w].ok;
    g_wfit[w].done = 1;
    int bi = carvis_find(carvis_custom_base()), wi = carvis_find(k_wheel_cars[w]);
    if (bi < 0 || wi < 0 || bi >= g_ncars || wi >= g_ncars) return 0;
    const CarVis *base = &g_cars[bi], *src = &g_cars[wi];
    int ba[MAX_BONES], sa[MAX_BONES], nb = axles_of(base, ba, MAX_BONES), ns = axles_of(src, sa, MAX_BONES);
    if (nb < 2 || ns < 1) return 0;
    f32 bx0 = base->axle_c[ba[nb - 1]].x, bx1 = base->axle_c[ba[0]].x, sx0 = src->axle_c[sa[ns - 1]].x, sx1 = src->axle_c[sa[0]].x, by = 0;
    for (int i = 0; i < nb; i++) by += base->axle_c[ba[i]].y / (f32)nb;
    memcpy(g_wfit[w].bones, src->wheel_bones, sizeof g_wfit[w].bones);
    memcpy(g_wfit[w].axle_c, src->axle_c, sizeof g_wfit[w].axle_c);
    for (int i = 0; i < ns; i++) { /* each axle: its x spread over the standard wheelbase, its centre at the standard axle height */
        int k = sa[i];
        Vec3 c = src->axle_c[k];
        f32 t = sx1 > sx0 + 0.01f ? (c.x - sx0) / (sx1 - sx0) : 0.5f;
        Vec3 d = v3(bx0 + t * (bx1 - bx0) - c.x, by - c.y, 0);
        g_wfit[w].bones[k].m[12] += d.x, g_wfit[w].bones[k].m[13] += d.y;
        g_wfit[w].axle_c[k] = v3_add(c, d);
    }
    /* the base car's own lift minus how much lower these wheels reach: the body keeps its place on the axles */
    f32 lo = model_min_y(src->wheels, g_wfit[w].bones, src->wheel_skel->nbones);
    g_wfit[w].lift = -lo;
    g_wfit[w].radius = src->radius > 0.3f ? src->radius : base->radius;
    LOG("car builder: wheels %d (%s): %d axles, lift %.2f (standard %.2f)", w, k_wheel_cars[w], ns, g_wfit[w].lift, base->lift);
    return g_wfit[w].ok = 1;
}
void carvis_wheels_onto(CarVis *cv, int w) {
    if (w <= 0 || !wheel_fit(w)) return; /* (0: the standard set it already has) */
    const CarVis *src = &g_cars[carvis_find(k_wheel_cars[w])];
    cv->wheels = src->wheels, cv->wheel_skel = src->wheel_skel;
    memcpy(cv->wheel_bones, g_wfit[w].bones, sizeof cv->wheel_bones);
    memcpy(cv->axle_c, g_wfit[w].axle_c, sizeof cv->axle_c);
    cv->lift = g_wfit[w].lift, cv->radius = g_wfit[w].radius;
}
void carvis_custom_wheels(int slot, int w) {
    if (slot >= 0 && slot < CARVIS_NCUSTOM && g_cust_on[slot]) carvis_wheels_onto(&g_cust[slot], w);
}

Mat4 carvis_body_xf(const CarVis *cv, const Mat4 *world) {
    Mat4 lift = m4_translate(v3(0, cv->lift + CAR_DRAW_LIFT, 0));
    return m4_mul(world, &lift);
}

static f32 g_spin;
void carvis_spin(f32 angle) { g_spin = angle; }
static f32 g_turret;
void carvis_turret(f32 yaw) { g_turret = yaw; }
void carvis_custom_turret(int slot, Model *turret, Vec3 at) {
    if (slot < 0 || slot >= CARVIS_NCUSTOM || !g_cust_on[slot]) return;
    CarVis *cv = &g_cust[slot];
    cv->turret = turret, cv->turret_at = at;
    cv->wheels = NULL, cv->wheel_skel = NULL, cv->lift = 0;
}

void carvis_draw_wheels(const CarVis *cv, const Mat4 *world, f32 roll, f32 k) {
    if (!cv->wheels) return;
    Mat4 lift = m4_translate(v3(0, cv->lift + CAR_DRAW_LIFT, 0)), m = m4_mul(world, &lift);
    if (!cv->wheel_skel) { r_draw_model(cv->wheels, &m); return; }
    static Mat4 rolled[MAX_BONES];
    f32 c = cosf(roll) * k, s = sinf(roll) * k;
    Mat4 rz = {{c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}; /* (no wider: the track stays) */
    for (int b = 0; b < cv->wheel_skel->nbones; b++) {
        if (b == 0) { rolled[b] = cv->wheel_bones[b]; continue; }
        Vec3 a = cv->axle_c[b];
        Mat4 t0 = m4_translate(v3_scale(a, -1.0f)), t1 = m4_translate(a), r1 = m4_mul(&rz, &t0), r2 = m4_mul(&t1, &r1);
        rolled[b] = m4_mul(&r2, &cv->wheel_bones[b]);
    }
    r_draw_skinned(cv->wheels, &m, rolled, cv->wheel_skel->nbones);
}

f32 g_carvis_driver_wide = 1.0f; /* (16-12: set by the game for Redbeard's own car - the burgers) */
void carvis_draw_ex(const CarVis *cv, const Model *body, const CarVis *drv, const Model *drv_model, const Mat4 *world) {
    Mat4 lift = m4_translate(v3(0, cv->lift + CAR_DRAW_LIFT, 0)), m = m4_mul(world, &lift);
    if (cv->has_pre) {
        Mat4 bm = m4_mul(&m, &cv->pre);
        r_draw_model(body ? body : cv->body, &bm);
    } else
        r_draw_model(body ? body : cv->body, &m);
    f32 spin = g_spin, tyaw = g_turret;
    g_spin = g_turret = 0;
    if (cv->turret) {
        f32 c = cosf(tyaw), sn = sinf(tyaw);
        Vec3 o = cv->turret_at;
        Mat4 ry = {{c, 0, -sn, 0, 0, 1, 0, 0, sn, 0, c, 0, o.x, o.y, o.z, 1}}, tm = m4_mul(&m, &ry);
        r_draw_model(cv->turret, &tm);
        return;
    }
    for (int r = 0; r < cv->nroller; r++) { /* round 55d: the ice buggy's rollers turn round their axles (z) */
        f32 c = cosf(spin), sn = sinf(spin);
        Vec3 o = cv->roller_c[r];
        Mat4 rz = {{c, sn, 0, 0, -sn, c, 0, 0, 0, 0, 1, 0, o.x, o.y, o.z, 1}}, rm = m4_mul(&m, &rz);
        r_draw_model(cv->roller, &rm);
    }
    if (cv->wheels) {
        if (cv->wheel_skel && spin != 0) { /* rolling: every axle turned about its centre, round the car's side (z) axis */
            static Mat4 rolled[MAX_BONES];
            f32 c = cosf(spin), s = sinf(spin);
            Mat4 rz = {{c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
            for (int b = 0; b < cv->wheel_skel->nbones; b++) {
                if (b == 0) { rolled[b] = cv->wheel_bones[b]; continue; }
                Vec3 a = cv->axle_c[b];
                Mat4 t0 = m4_translate(v3_scale(a, -1.0f)), t1 = m4_translate(a);
                Mat4 r1 = m4_mul(&rz, &t0), r2 = m4_mul(&t1, &r1);
                rolled[b] = m4_mul(&r2, &cv->wheel_bones[b]);
            }
            r_draw_skinned(cv->wheels, &m, rolled, cv->wheel_skel->nbones);
        } else if (cv->wheel_skel) {
            r_draw_skinned(cv->wheels, &m, cv->wheel_bones, cv->wheel_skel->nbones);
        } else {
            r_draw_model(cv->wheels, &m);
        }
    }
    if (drv && drv->driver && drv->driver_skel) { /* the driver sits in this car's seat */
        Mat4 seat = m4_translate(cv->mount), d = m4_mul(&m, &seat);
        if (g_carvis_driver_wide > 1.001f) /* 16-12: Redbeard full of burgers - wider sideways (and a bit deeper), out over the doors */
            for (int k = 0; k < 3; k++) d.m[8 + k] *= g_carvis_driver_wide, d.m[k] *= 1.0f + (g_carvis_driver_wide - 1.0f) * 0.4f;
        r_draw_skinned(drv_model ? drv_model : drv->driver, &d, drv->driver_bones, drv->driver_skel->nbones);
    }
    if (cv->glass && (!body || body != cv->burnt)) {
        if (!g_glass_wait) glass_one(cv->glass, &m);
        else if (g_nglass < MAX_GLASS) g_glass[g_nglass].m = cv->glass, g_glass[g_nglass++].at = m;
    }
}

void carvis_custom_seat(int slot, f32 dx) {
    if (slot >= 0 && slot < CARVIS_NCUSTOM && g_cust_on[slot]) g_cust[slot].mount.x += dx;
}
Vec3 carvis_seat(const CarVis *cv, const Mat4 *world) {
    Mat4 lift = m4_translate(v3(0, cv->lift + CAR_DRAW_LIFT, 0)), m = m4_mul(world, &lift);
    return m4_point(&m, cv->mount);
}

void carvis_draw_as(const CarVis *cv, const CarVis *drv, const Mat4 *world) { carvis_draw_ex(cv, NULL, drv, NULL, world); }

void carvis_draw(const CarVis *cv, const Mat4 *world, int draw_driver) {
    carvis_draw_ex(cv, NULL, draw_driver ? cv : NULL, NULL, world);
}
