/* The open world: our own generator, dressed with textures and props ripped from the player's own LEGO Racers disc
 * (flat colours if missing).
 *
 * Map: one pirate island (centre ISL_CX; height map, roads, tunnels, town, harbour, gang bases ...) with the smaller
 * islands around it (the knights' island, the desert island, Ben Gunn's island, the Ice Planet through a portal).
 * This file holds the state and the shared helpers; the topics are in the files in gen/, which this file includes (one
 * translation unit).
 *
 * The world is cut into models = culling units; collision is a plain triangle soup (grid-indexed by world_finalize). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../asset/shapes.h"
#include "../asset/meshbuild.h"
#include "../asset/arttex.h"
#include "../asset/signfont.h"
#include "../render/render.h"
#include "../platform/platform.h"
#include "world.h"
#include "../game/lang.h"
#include "../game/carbuild.h" /* (21-12: the car builder's bricks as props: bpl_prop) */

#define CURB 0.8f
#define BRICK_H 4.8f
#define MAX_CV 60000
#define MAX_CT 40000
#define MAX_INST 3000

enum { S_ROAD, S_WALL, S_GRASS, S_GONE, S_JUMP, S_COUNT };
static const char g_surf[S_COUNT][16] = {"road", "wall", "grass", "go_thru", "jump"}; /* go_thru: smashed props */

static const u32 g_colors[] = {0xC91A09, 0x0055BF, 0xF2CD37, 0xF4F4F4, 0x237841,
                               0xE4CD9E, 0xFE8A18, 0xA0A5A9, 0x6C6E68, 0x1B2A34};
#define GRASS_RGB 0x2e8b3a
#define WINDOW_RGB 0x24364f

enum { ST_CITY, ST_CASTLE, ST_DESERT, ST_PIRATE, ST_SPACE, ST_ICE };

typedef struct {
    const char *name;
    int style;
    const char *road, *ground, *wall, *roof; /* ripped texture paths */
    u32 ground_rgb, lot_rgb, wall_rgb[4];
    const char *tracks[3];                   /* (the race folders it comes from) */
    const char *props[6];                    /* ripped models used as decoration */
} Theme;

static const Theme g_themes[] = {
    {"PIRATE HARBOUR", ST_PIRATE, "gamedata/racec0r0/rkroad4.brt", "gamedata/racec0r0/rkgrass.brt",
     "gamedata/racec0r1/plnwal2.brt", "gamedata/racec0r1/redroof.brt", 0x3d8a3d, 0xc8b080,
     {0xF2CD37, 0xF4F4F4, 0xE4CD9E, 0xF2CD37}, {"racec0r1", "racec1r1", "racec2r1"},
     {"gamedata/racec0r1/barrel.brm", "gamedata/racec0r1/boxes.brm", "gamedata/racec2r1/skulltwr.brm",
      "gamedata/racec2r1/lookout.brm", "gamedata/racec0r1/palm00.brm", "gamedata/racec0r1/crane.brm"}},
};
#define NTHEMES ((int)(sizeof g_themes / sizeof g_themes[0]))

/* ---- generator state (static buffers, copied to the arena at the end) ---- */
/* round 68: heap scratch while the world is built (1 MB of Wii MEM1 BSS before), freed once copied into the arena */
static Vec3 *g_cv;
static CollTri *g_ct;
static int g_ncv, g_nct;
static u32 g_rng;
static f32 g_by = CURB;            /* ground height that buildings stand on */
static const Mat4 *g_cxf;          /* optional transform applied to collision geometry */
static Arena *g_a;
static const char *g_root;
static World *g_w;
static const Theme *T;                       /* current theme */
static u32 t_road, t_ground, t_wall, t_roof, t_studs, t_grass;
static Model *g_props[6];
static f32 g_prop_scale[6];
static int g_nprops;
/* extra LR pirate materials and pieces cut from the original pirate track (tools/ripper/kit.py) */
static u32 t_window, t_door, t_planks, t_water, t_cliff, t_house;
static Model *g_palms[4];
static Model *g_clutter[6]; /* crates, barrels, cart, treasure chest, torch: life along the streets */
static f32 g_clutter_sc[6];
static int g_npalms;
static Model *g_m_forbid, *g_m_sign, *g_m_boxes, *g_m_cart, *g_m_crane, *g_m_cbase;

static u32 rnd(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}
static f32 frnd(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)(rnd() & 0xffff) / 65535.0f; }

/* 18-12: a collision vertex at exactly the same place is shared (each quad had 4 of its own: the 60000 ran out - the dungeon,
 * built late, had no floor: he fell through it at the ladder's foot). Same positions, same triangles in the same order. */
#define CV_HASH (1u << 17)
static u16 *g_cvh; /* index, 0xffff empty (reset with g_ncv); malloc'd while the world is built, like g_cv */
static int g_cv_shared;
static u16 cv_add(Vec3 p) {
    u32 bx, by, bz;
    memcpy(&bx, &p.x, 4), memcpy(&by, &p.y, 4), memcpy(&bz, &p.z, 4);
    u32 h = ((bx * 73856093u) ^ (by * 19349663u) ^ (bz * 83492791u)) & (CV_HASH - 1);
    for (u32 k = 0; k < 64; k++, h = (h + 1) & (CV_HASH - 1)) {
        u16 e = g_cvh ? g_cvh[h] : 0xffff;
        if (!g_cvh) break;
        if (e == 0xffff || (int)e >= g_ncv) { /* empty (or left by a rolled-back site): ours */
            g_cvh[h] = (u16)g_ncv;
            break;
        }
        if (!memcmp(&g_cv[e], &p, sizeof p)) { g_cv_shared++; return e; }
    }
    g_cv[g_ncv] = p;
    return (u16)g_ncv++;
}
static void cquad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, int surf) {
    if (g_ncv + 4 > MAX_CV || g_nct + 2 > MAX_CT) return;
    if (g_cxf) {
        a = m4_point(g_cxf, a); b = m4_point(g_cxf, b);
        c = m4_point(g_cxf, c); d = m4_point(g_cxf, d);
    }
    u16 ia = cv_add(a), ib = cv_add(b), ic = cv_add(c), id = cv_add(d);
    g_ct[g_nct++] = (CollTri){ia, ib, ic, (u16)surf};
    g_ct[g_nct++] = (CollTri){ia, ic, id, (u16)surf};
}

static void ctri(Vec3 a, Vec3 b, Vec3 c, int surf) {
    if (g_ncv + 3 > MAX_CV || g_nct + 1 > MAX_CT) return;
    if (g_cxf) {
        a = m4_point(g_cxf, a); b = m4_point(g_cxf, b); c = m4_point(g_cxf, c);
    }
    u16 ia = cv_add(a), ib = cv_add(b), ic = cv_add(c);
    g_ct[g_nct++] = (CollTri){ia, ib, ic, (u16)surf};
}

static void cbox(Vec3 n, Vec3 x) {
    cquad(v3(n.x, x.y, n.z), v3(n.x, x.y, x.z), v3(x.x, x.y, x.z), v3(x.x, x.y, n.z), S_WALL);
    cquad(v3(x.x, n.y, n.z), v3(x.x, x.y, n.z), v3(x.x, x.y, x.z), v3(x.x, n.y, x.z), S_WALL);
    cquad(v3(n.x, n.y, x.z), v3(n.x, x.y, x.z), v3(n.x, x.y, n.z), v3(n.x, n.y, n.z), S_WALL);
    cquad(v3(x.x, n.y, x.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z), v3(n.x, n.y, x.z), S_WALL);
    cquad(v3(n.x, n.y, n.z), v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, n.y, n.z), S_WALL);
}

/* 22-12: a pitched roof that can be stood on: the two slopes (a0 b0 b1 a1, c1 b1 b0 c0 - as drawn) and the two gables (base x0/x1 at
 * height top, z0..z1, the ridge at zm) - the walls' box stops at the eaves */
static void roof_coll(Vec3 a0, Vec3 a1, Vec3 b0, Vec3 b1, Vec3 c0, Vec3 c1, f32 x0, f32 x1, f32 top, f32 z0, f32 z1, f32 zm) {
    cquad(a0, b0, b1, a1, S_ROAD);
    cquad(c1, b1, b0, c0, S_ROAD);
    ctri(v3(x0, top, z0), v3(x0, b0.y, zm), v3(x0, top, z1), S_WALL);
    ctri(v3(x1, top, z1), v3(x1, b1.y, zm), v3(x1, top, z0), S_WALL);
    if (plat_getenv("BRW_LOGROOF")) { Vec3 c = v3((x0 + x1) * 0.5f, b0.y, zm); if (g_cxf) c = m4_point(g_cxf, c); LOG("roof ridge at %.0f %.1f %.0f", c.x, c.y, c.z); }
}

static void add_wspot(Vec3 p, int kind) { /* a weapon waiting at a fixed spot (World.wspot) */
    if (g_w->nwspot < (int)(sizeof g_w->wspot / sizeof *g_w->wspot)) g_w->wspot[g_w->nwspot].p = p, g_w->wspot[g_w->nwspot++].kind = kind;
}

static WorldInst *add_inst(Model *m, Mat4 xf, Vec3 center, f32 radius) {
    if (!m || g_w->ninst >= MAX_INST) return NULL;
    WorldInst *wi = &g_w->inst[g_w->ninst++];
    memset(wi, 0, sizeof *wi); /* (the arena is not zeroed: lod / hidden were garbage - Wii MEM2 especially) */
    wi->model = m;
    wi->xf = xf;
    wi->pos = center;
    wi->radius = radius;
    return wi;
}

/* ---- building blocks ---- */

/* textured box (falls back to a plain coloured brick when the texture is missing) */
static void tbox(MeshBuilder *mb, u32 tex, Vec3 n, Vec3 x, u32 rgb, f32 tile) {
    if (!tex && (x.x - n.x) * (x.y - n.y) + (x.y - n.y) * (x.z - n.z) + (x.x - n.x) * (x.z - n.z) > 12.0f) { /* 19-12 (2: the
                               * flat-coloured buildings looked dull): a big plain wall gets a quiet plaster surface, still its colour */
        tex = art_tex(ART_SURF_PLASTER);
        if (tile < 6.0f) tile = 10.0f;
        if (tex) { mb_texture(mb, tex); mb_box_tiled(mb, n, x, rgb, tile); mb_texture(mb, 0); return; }
    }
    if (tex) {
        mb_texture(mb, tex);
        mb_box_tiled(mb, n, x, rgb, tile);
    } else {
        mb_box(mb, n, x, rgb);
    }
}

/* 19-12: our own textures (asset/arttex.c): a material box (light grey texture tinted rgb, tile = units per repeat)
 * and a picture on a wall: centre c, r = the viewer's right (horizontal, unit), w x h */
static void art_box(MeshBuilder *mb, int art, Vec3 n, Vec3 x, u32 rgb, f32 tile) {
    u32 t = art_tex(art);
    if (!t) { mb_box(mb, n, x, rgb); return; }
    mb_texture(mb, t);
    mb_box_tiled(mb, n, x, rgb, tile);
    mb_texture(mb, 0);
}
/* 19-12 (2): a plain box - a big one (a wall, a pillar, a slab) gets a quiet surface texture in its own colour (art: ART_SURF_PLASTER,
 * ART_CONCRETE ...), a small one (a trim, a handle) stays a plain coloured box */
static void pbox(MeshBuilder *mb, int art, Vec3 n, Vec3 x, u32 rgb) {
    f32 dx = x.x - n.x, dy = x.y - n.y, dz = x.z - n.z;
    f32 a = MAX(dx * dy, MAX(dy * dz, dx * dz));
    if (a > 10.0f && MAX(dx, MAX(dy, dz)) > 3.5f && MIN(dx, MIN(dy, dz)) > 0.3f) art_box(mb, art, n, x, rgb, 10.0f); /* (not a thin flag / board) */
    else mb_box(mb, n, x, rgb);
}
static void art_decal(MeshBuilder *mb, int art, Vec3 c, Vec3 r, f32 w, f32 h) {
    u32 t = art_tex(art);
    if (!t) return;
    Vec3 rr = v3_scale(r, w * 0.5f), up = v3(0, h * 0.5f, 0);
    mb_texture(mb, t);
    mb_quad_uv(mb, v3_sub(v3_add(c, rr), up), v3_add(v3_add(c, rr), up), v3_add(v3_sub(c, rr), up), v3_sub(v3_sub(c, rr), up), 1, 1, 0, 0, 0xe8e8e8, 1.0f);
    mb_texture(mb, 0);
}

/* 29-12: a turned shape round the y axis (a post, a foot, a hat): n sides, radius r0 at y0 to r1 at y1, a lid on top or not */
static void turned(MeshBuilder *mb, int n, f32 r0, f32 r1, f32 y0, f32 y1, u32 rgb, int lid) {
    for (int k = 0; k < n; k++) {
        f32 a0 = 6.2831853f * (f32)k / (f32)n, a1 = 6.2831853f * (f32)(k + 1) / (f32)n, am = (a0 + a1) * 0.5f;
        f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1), sh = 0.76f + 0.1f * cosf(am) - 0.09f * sinf(am) + (r1 < r0 * 0.5f ? 0.08f : 0.0f);
        mb_quad(mb, v3(c0 * r0, y0, s0 * r0), v3(c0 * r1, y1, s0 * r1), v3(c1 * r1, y1, s1 * r1), v3(c1 * r0, y0, s1 * r0), rgb, sh);
        if (lid) mb_quad(mb, v3(0, y1, 0), v3(c1 * r1, y1, s1 * r1), v3(c0 * r1, y1, s0 * r1), v3(0, y1, 0), rgb, 1.0f);
    }
}
/* the same standing at (x, y, z) */
static void turned_at(MeshBuilder *mb, Vec3 p, int n, f32 r0, f32 r1, f32 h, u32 rgb, int lid) {
    sh_turn(mb, p, n, r0, r1, h, rgb, lid);
}
/* a picture on a wall facing -z (d -1) or +z (1): x0..x1 (x0 < x1), y0..y1 at z, tinted */
static void wall_pic(MeshBuilder *mb, int art, f32 x0, f32 x1, f32 y0, f32 y1, f32 z, int d, u32 rgb, f32 sh) {
    mb_texture(mb, art_tex(art));
    if (d < 0) mb_quad_uv(mb, v3(x0, y0, z), v3(x0, y1, z), v3(x1, y1, z), v3(x1, y0, z), 1, 1, 0, 0, rgb, sh);
    else mb_quad_uv(mb, v3(x1, y0, z), v3(x1, y1, z), v3(x0, y1, z), v3(x0, y0, z), 1, 1, 0, 0, rgb, sh);
    mb_texture(mb, 0);
}

/* only some of a box's faces (1 -x, 2 +x, 4 -z, 8 +z, 16 top): blocks and boards set into a wall */
static void face_box(MeshBuilder *mb, int f, Vec3 n, Vec3 x, u32 rgb) {
    if (f & 16) mb_quad(mb, v3(n.x, x.y, n.z), v3(n.x, x.y, x.z), v3(x.x, x.y, x.z), v3(x.x, x.y, n.z), rgb, 1.0f);
    if (f & 2) mb_quad(mb, v3(x.x, n.y, n.z), v3(x.x, x.y, n.z), v3(x.x, x.y, x.z), v3(x.x, n.y, x.z), rgb, 0.82f);
    if (f & 1) mb_quad(mb, v3(n.x, n.y, x.z), v3(n.x, x.y, x.z), v3(n.x, x.y, n.z), v3(n.x, n.y, n.z), rgb, 0.62f);
    if (f & 8) mb_quad(mb, v3(x.x, n.y, x.z), v3(x.x, x.y, x.z), v3(n.x, x.y, x.z), v3(n.x, n.y, x.z), rgb, 0.72f);
    if (f & 4) mb_quad(mb, v3(n.x, n.y, n.z), v3(n.x, x.y, n.z), v3(x.x, x.y, n.z), v3(x.x, n.y, n.z), rgb, 0.9f);
}
/* a beam between two points (square, half width r): braces, rails, rafters */
static void beam(MeshBuilder *mb, Vec3 a, Vec3 b, f32 r, u32 rgb) {
    Vec3 d = v3_norm(v3_sub(b, a)), s = v3_norm(v3_cross(d, fabsf(d.y) > 0.9f ? v3(1, 0, 0) : v3(0, 1, 0))), u = v3_cross(s, d);
    Vec3 c[4] = {v3_scale(v3_add(s, u), r), v3_scale(v3_sub(u, s), r), v3_scale(v3_add(s, u), -r), v3_scale(v3_sub(s, u), r)};
    for (int k = 0; k < 4; k++) {
        Vec3 p = c[k], q = c[(k + 1) & 3], m = v3_norm(v3_add(p, q));
        mb_quad(mb, v3_add(a, p), v3_add(b, p), v3_add(b, q), v3_add(a, q), rgb, 0.78f + 0.2f * m.y - 0.08f * m.z);
    }
}
/* a round, tapering rod between two points: gun barrels, spars, horns, logs */
static void rod(MeshBuilder *mb, Vec3 a, Vec3 b, f32 r0, f32 r1, int n, u32 rgb) {
    sh_rod(mb, a, b, r0, r1, n, rgb, 0);
}
/* turned() with a texture round it: u repeats round it, v up it */
static void turned_tex(MeshBuilder *mb, int art, int n, f32 r0, f32 r1, f32 y0, f32 y1, u32 rgb, f32 u, f32 v) {
    mb_texture(mb, art_tex(art));
    for (int k = 0; k < n; k++) {
        f32 a0 = 6.2831853f * (f32)k / (f32)n, a1 = 6.2831853f * (f32)(k + 1) / (f32)n, am = (a0 + a1) * 0.5f;
        f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        mb_quad_uv(mb, v3(c0 * r0, y0, s0 * r0), v3(c0 * r1, y1, s0 * r1), v3(c1 * r1, y1, s1 * r1), v3(c1 * r0, y0, s1 * r0), u * k / n, v, u * (k + 1) / n, 0, rgb, 0.8f + 0.1f * cosf(am) - 0.1f * sinf(am));
    }
    mb_texture(mb, 0);
}
/* a tiled hip roof: eaves at y0, half sizes hx, hz, up to a point at y1 */
static void hip_roof(MeshBuilder *mb, int art, f32 cx, f32 cz, f32 hx, f32 hz, f32 y0, f32 y1, u32 rgb) {
    Vec3 t = v3(cx, y1, cz), p[4] = {v3(cx - hx, y0, cz - hz), v3(cx + hx, y0, cz - hz), v3(cx + hx, y0, cz + hz), v3(cx - hx, y0, cz + hz)};
    static const f32 sh[4] = {1.0f, 0.88f, 0.76f, 0.7f};
    mb_texture(mb, art_tex(art));
    for (int k = 0; k < 4; k++) mb_quad_uv(mb, p[k], t, t, p[(k + 1) & 3], 0, 1, hx / 3.5f, 0, rgb, sh[k]);
    mb_texture(mb, 0);
    mb_quad(mb, p[0], p[1], p[2], p[3], rgb, 0.45f);
}
/* 30-12: leaves are pictures with a see-through edge on crossed cards. One card, seen from both sides: foot's middle p, r half its width
 * (a vector), u its height; the colour at the foot and at the top */
static void leaf_card(MeshBuilder *mb, Vec3 p, Vec3 r, Vec3 u, u32 lo, u32 hi) {
    Vec3 a = v3_sub(p, r), b = v3_add(p, r);
    Vec3 q[4] = {a, v3_add(a, u), v3_add(b, u), b}, w[4] = {b, v3_add(b, u), v3_add(a, u), a};
    static const f32 uq[8] = {0, 1, 0, 0, 1, 0, 1, 1}, uw[8] = {1, 1, 1, 0, 0, 0, 0, 1};
    const u32 c[4] = {lo, hi, hi, lo};
    mb_quad4(mb, q, uq, c), mb_quad4(mb, w, uw, c);
}
static u32 rgb_k(u32 c, f32 k) {
    int r = (int)((f32)(c >> 16 & 255) * k), g = (int)((f32)(c >> 8 & 255) * k), b = (int)((f32)(c & 255) * k);
    return (u32)(MIN(r, 255) << 16 | MIN(g, 255) << 8 | MIN(b, 255));
}
/* a clump of leaves round c, r wide and ry high (half sizes): three upright cards and two leaning ones */
static void leaf_clump(MeshBuilder *mb, Vec3 c, f32 r, f32 ry, f32 turn, u32 rgb) {
    const u32 lo = rgb_k(rgb, 0.62f), hi = rgb_k(rgb, 1.12f);
    mb_texture(mb, art_tex(ART_LEAVES));
    for (int k = 0; k < 3; k++) {
        f32 a = turn + (f32)k * 1.0471976f, ca = cosf(a), sa = sinf(a);
        leaf_card(mb, v3(c.x, c.y - ry, c.z), v3(ca * r, 0, sa * r), v3(0, 2.0f * ry, 0), lo, hi);
    }
    for (int k = 0; k < 2; k++) {
        f32 a = turn + 0.5f + (f32)k * 1.5707963f, ca = cosf(a), sa = sinf(a), t = k ? 0.35f : -0.35f;
        Vec3 u = v3(-sa * 1.8f * r, t * 1.8f * ry, ca * 1.8f * r);
        leaf_card(mb, v3_sub(v3(c.x, c.y + ry * 0.12f, c.z), v3_scale(u, 0.5f)), v3(ca * r * 0.9f, 0, sa * r * 0.9f), u, rgb_k(rgb, 0.9f), rgb_k(rgb, 1.05f));
    }
    mb_texture(mb, 0);
}
/* ---- pictures out of the shared ones: things cut out (ART_THINGS), surfaces wrapped round (ART_WRAPS); pixels in 128 x 128 ---- */
enum { PIC_TACO, PIC_RED_FISH, PIC_SILVER_FISH, PIC_SLIME, PIC_CUTLASS, PIC_SAUCE, PIC_CHILLI, PIC_TARGET, PIC_CACTUS, PIC_STRAW, PIC_BARREL, PIC_ICE };
static const struct { u8 art, x, y, w, h; } k_pic[] = {
    {ART_THINGS, 0, 0, 64, 32}, {ART_THINGS, 64, 0, 64, 32}, {ART_THINGS, 0, 32, 64, 32}, {ART_THINGS, 64, 32, 64, 32}, {ART_THINGS, 0, 64, 16, 64},
    {ART_THINGS, 16, 64, 24, 48}, {ART_THINGS, 40, 64, 32, 64}, {ART_THINGS, 80, 64, 48, 48},
    {ART_WRAPS, 0, 0, 64, 64}, {ART_WRAPS, 64, 0, 64, 64}, {ART_WRAPS, 0, 64, 64, 64}, {ART_WRAPS, 64, 64, 64, 64}};
static void pic_uv(int pic, f32 s, f32 t, f32 *uv) { /* s, t 0..1 from its top left, half a pixel inside the edge */
    uv[0] = ((f32)k_pic[pic].x + 0.5f + s * ((f32)k_pic[pic].w - 1.0f)) / 128.0f, uv[1] = ((f32)k_pic[pic].y + 0.5f + t * ((f32)k_pic[pic].h - 1.0f)) / 128.0f;
}
/* a piece (s0..s1, t0..t1) of a picture on a four-sided face: p[0] its top left, then anticlockwise; back 1: both sides */
static void pic_quad(MeshBuilder *mb, int pic, const Vec3 p[4], f32 s0, f32 t0, f32 s1, f32 t1, u32 rgb, f32 sh, int back) {
    f32 uv[8], ub[8];
    u32 c = rgb_k(rgb, sh), c4[4] = {c, c, c, c};
    Vec3 q[4];
    pic_uv(pic, s0, t0, uv), pic_uv(pic, s0, t1, uv + 2), pic_uv(pic, s1, t1, uv + 4), pic_uv(pic, s1, t0, uv + 6);
    mb_texture(mb, art_tex(k_pic[pic].art));
    mb_quad4(mb, p, uv, c4);
    if (back) {
        for (int k = 0; k < 4; k++) q[k] = p[3 - k], ub[k * 2] = uv[6 - k * 2], ub[k * 2 + 1] = uv[7 - k * 2];
        mb_quad4(mb, q, ub, c4);
    }
    mb_texture(mb, 0);
}
/* a cut-out thing with a body: the picture on both sides, bulging out in the middle. c = its middle, r / u = half its width / height
 * (the picture's right and up), fat = how far it bulges to each side; sides 1: only the side the picture faces, 2 both */
static void pic_puff(MeshBuilder *mb, int pic, Vec3 c, Vec3 r, Vec3 u, f32 fat, int sides, u32 rgb) {
    static const f32 col[6] = {-1.0f, -0.62f, -0.2f, 0.25f, 0.65f, 1.0f}, bulge[6] = {0.0f, 0.75f, 1.0f, 0.85f, 0.4f, 0.0f};
    Vec3 n = v3_norm(v3_cross(r, u));
    for (int sd = 0; sd < sides; sd++)
        for (int k = 0; k < 5; k++)
            for (int j = 0; j < 2; j++) { /* the upper and the lower half */
                Vec3 p[4];
                for (int q = 0; q < 4; q++) {
                    int e = k + (q >= 2), low = q == 1 || q == 2;
                    f32 h = (f32)(1 - j - low), o = h == 0.0f ? bulge[e] * fat : 0.0f;
                    p[q] = v3_add(v3_add(c, v3_scale(r, col[e])), v3_add(v3_scale(u, h), v3_scale(n, sd ? -o : o)));
                }
                f32 s0 = (col[k] + 1.0f) * 0.5f, s1 = (col[k + 1] + 1.0f) * 0.5f, t0 = (f32)j * 0.5f, t1 = t0 + 0.5f, sh = j ? 0.82f : 1.0f;
                if (!sd) pic_quad(mb, pic, p, s0, t0, s1, t1, rgb, sh, 0);
                else {
                    Vec3 b[4] = {p[3], p[2], p[1], p[0]};
                    pic_quad(mb, pic, b, s1, t0, s0, t1, rgb, sh * 0.9f, 0);
                }
            }
}
/* a surface wrapped once round a turned body standing at p: nr rings of radius r at height y (times s) */
static void pic_turn(MeshBuilder *mb, int pic, Vec3 p, int n, const f32 *r, const f32 *y, int nr, f32 s, u32 rgb) {
    f32 h = y[nr - 1] - y[0];
    for (int j = 0; j + 1 < nr; j++)
        for (int k = 0; k < n; k++) {
            f32 a0 = 6.2831853f * (f32)k / (f32)n, a1 = 6.2831853f * (f32)(k + 1) / (f32)n, c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
            f32 ra = r[j] * s, rb = r[j + 1] * s, ya = p.y + y[j] * s, yb = p.y + y[j + 1] * s, up = (ra - rb) / (fabsf(ra - rb) + yb - ya + 1e-4f);
            Vec3 q[4] = {v3(p.x + c0 * rb, yb, p.z + s0 * rb), v3(p.x + c0 * ra, ya, p.z + s0 * ra), v3(p.x + c1 * ra, ya, p.z + s1 * ra), v3(p.x + c1 * rb, yb, p.z + s1 * rb)};
            Vec3 w[4] = {q[1], q[0], q[3], q[2]};
            f32 sh = 0.86f + 0.1f * cosf((a0 + a1) * 0.5f) - 0.08f * sinf((a0 + a1) * 0.5f) + 0.1f * up;
            pic_quad(mb, pic, w, (f32)k / (f32)n, 1.0f - (y[j] - y[0]) / h, (f32)(k + 1) / (f32)n, 1.0f - (y[j + 1] - y[0]) / h, rgb, sh, 0);
        }
}
/* striped sail cloth on a frame: o = the back edge's corner, along = the back edge, out = from the back edge to the front one (falling);
 * it sags a little, a rounded flap hangs under every stripe */
static void awning(MeshBuilder *mb, Vec3 o, Vec3 along, Vec3 out, int n, const u32 *cols, int ncols) {
    int turn = v3_cross(out, along).y < 0;
    f32 w = v3_len(along) / (f32)n, fl = MIN(0.55f, w * 0.4f);
    mb_plain_kind(PLAIN_CLOTH);
    for (int k = 0; k < n; k++) {
        u32 c = cols[k % ncols];
        Vec3 a = v3_add(o, v3_scale(along, (f32)k / (f32)n)), b = v3_add(o, v3_scale(along, (f32)(k + 1) / (f32)n));
        Vec3 am = v3_add(v3_add(a, v3_scale(out, 0.5f)), v3(0, -0.22f, 0)), bm = v3_add(v3_add(b, v3_scale(out, 0.5f)), v3(0, -0.22f, 0));
        Vec3 af = v3_add(a, out), bf = v3_add(b, out), d = v3_scale(v3_sub(b, a), 0.22f);
        Vec3 al = v3_add(af, v3(0, -fl, 0)), bl = v3_add(bf, v3(0, -fl, 0)), a2 = v3_add(v3_add(al, d), v3(0, -fl * 0.7f, 0)), b2 = v3_add(v3_sub(bl, d), v3(0, -fl * 0.7f, 0));
        Vec3 f[4][4] = {{a, am, bm, b}, {am, af, bf, bm}, {af, al, bl, bf}, {al, a2, b2, bl}};
        static const f32 sh[4] = {1.0f, 0.95f, 0.88f, 0.84f};
        for (int q = 0; q < 4; q++) {
            Vec3 *g = f[q];
            Vec3 t = v3_scale(v3_norm(v3_cross(v3_sub(g[1], g[0]), v3_sub(g[3], g[0]))), turn ? 0.07f : -0.07f), i[4]; /* the inside: a little behind */
            for (int e = 0; e < 4; e++) i[e] = v3_add(g[e], t);
            if (turn) mb_quad(mb, g[3], g[2], g[1], g[0], c, sh[q]), mb_quad(mb, i[0], i[1], i[2], i[3], c, sh[q] * 0.62f);
            else mb_quad(mb, g[0], g[1], g[2], g[3], c, sh[q]), mb_quad(mb, i[3], i[2], i[1], i[0], c, sh[q] * 0.62f);
        }
    }
    mb_plain_kind(-1);
}
static void barrel_at(MeshBuilder *mb, Vec3 p, f32 s) { /* a wooden barrel: bulging, its staves and iron hoops a picture, a sunk lid */
    static const f32 r[5] = {0.92f, 1.12f, 1.2f, 1.12f, 0.92f}, y[5] = {0, 0.7f, 1.4f, 2.1f, 2.8f};
    pic_turn(mb, PIC_BARREL, p, 10, r, y, 5, s, 0xFFFFFF);
    turned_at(mb, v3(p.x, p.y + 2.6f * s, p.z), 10, 0.88f * s, 0.88f * s, 0.05f * s, 0x6E4A2C, 1);
}
static void crate_at(MeshBuilder *mb, Vec3 p, f32 w, f32 h, f32 d) { /* a crate of old boards with a frame (half sizes w, d) */
    art_box(mb, ART_FENCE, v3(p.x - w, p.y, p.z - d), v3(p.x + w, p.y + h, p.z + d), 0xF0DCB8, 2.6f);
    const f32 e = 0.12f, b = MIN(w, h) * 0.22f;
    for (int k = 0; k < 2; k++) {
        f32 y0 = k ? p.y + h - b : p.y;
        face_box(mb, 31, v3(p.x - w - e, y0, p.z - d - e), v3(p.x + w + e, y0 + b, p.z + d + e), 0x7E6444);
    }
    for (int c = 0; c < 4; c++) {
        f32 x = c & 1 ? p.x + w + e - b : p.x - w - e, z = c & 2 ? p.z + d + e - b : p.z - d - e;
        face_box(mb, (c & 1 ? 2 : 1) | (c & 2 ? 8 : 4), v3(x, p.y + b, z), v3(x + b, p.y + h - b, z + b), 0x7E6444);
    }
}

/* solid textured box + collision, local coords relative to block origin o */
static void solid(MeshBuilder *mb, Vec3 o, u32 tex, Vec3 n, Vec3 x, u32 rgb, f32 tile) {
    tbox(mb, tex, n, x, rgb, tile);
    cbox(v3_add(o, n), v3_add(o, x));
}


/* crenellations along the top edge of a box (castle style) */
static int bridge_gap(int anchor, f32 wx, f32 wz); /* (gen/bridges.c: a rope bridge comes in here - leave the railing open) */
static int g_cren_anchor = -1; static Vec3 g_cren_o; /* round 69: the knights' keep - no merlons where a bridge comes in */
#define CREN_OPEN(cx, cz) (g_cren_anchor >= 0 && bridge_gap(g_cren_anchor, g_cren_o.x + (cx), g_cren_o.z + (cz)))
static f32 g_cren_h = 2.5f; /* merlon height (round 69: the guard house's are lower - you hop over them) */
static void crenels(MeshBuilder *mb, f32 x0, f32 z0, f32 x1, f32 z1, f32 y, u32 rgb) {
    for (f32 x = x0; x + 2 <= x1; x += 5) {
        if (!CREN_OPEN(x + 1.25f, z0 + 1)) tbox(mb, t_wall, v3(x, y, z0), v3(x + 2.5f, y + g_cren_h, z0 + 2), rgb, BRICK_H * 2);
        if (!CREN_OPEN(x + 1.25f, z1 - 1)) tbox(mb, t_wall, v3(x, y, z1 - 2), v3(x + 2.5f, y + g_cren_h, z1), rgb, BRICK_H * 2);
    }
    for (f32 z = z0 + 5; z + 2 <= z1 - 3; z += 5) {
        if (!CREN_OPEN(x0 + 1, z + 1.25f)) tbox(mb, t_wall, v3(x0, y, z), v3(x0 + 2, y + g_cren_h, z + 2.5f), rgb, BRICK_H * 2);
        if (!CREN_OPEN(x1 - 1, z + 1.25f)) tbox(mb, t_wall, v3(x1 - 2, y, z), v3(x1, y + g_cren_h, z + 2.5f), rgb, BRICK_H * 2);
    }
}

/* a square tower, looks only (the caller adds its collision box: with g_cxf unset a box here landed near world 0,0) */
static void tower_look(MeshBuilder *mb, f32 cx, f32 cz, f32 r, f32 h, u32 rgb) {
    tbox(mb, t_wall, v3(cx - r, g_by, cz - r), v3(cx + r, g_by + h, cz + r), rgb, BRICK_H * 2);
    crenels(mb, cx - r, cz - r, cx + r, cz + r, g_by + h, rgb);
}







/* footprint of a ripped model: bbox of the vertices in its lowest 15% (trunk, posts, wall
 * foot). LR models are not centred on their origin (a tower can sit 40 units off it). */
typedef struct { f32 cx, cz, hx, hz; } Foot;
static Foot model_foot(const Model *m) {
    const BrmHeader *h = m->h;
    f32 ps = 1.0f / (f32)(1 << h->pos_frac), cut = h->bmin[1] + (h->bmax[1] - h->bmin[1]) * 0.15f;
    f32 x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
    for (u32 i = 0; i < h->nverts; i++) {
        const BrmVert *v = &m->verts[i];
        if (v->pos[1] * ps > cut) continue;
        f32 x = v->pos[0] * ps, z = v->pos[2] * ps;
        x0 = MIN(x0, x); x1 = MAX(x1, x);
        z0 = MIN(z0, z); z1 = MAX(z1, z);
    }
    if (x0 > x1) { /* no vertices down there: use the whole bbox */
        x0 = h->bmin[0]; x1 = h->bmax[0];
        z0 = h->bmin[2]; z1 = h->bmax[2];
    }
    return (Foot){(x0 + x1) * 0.5f, (z0 + z1) * 0.5f, (x1 - x0) * 0.5f, (z1 - z0) * 0.5f};
}

/* Place a ripped model with its foot centred at (x,z) relative to origin o, standing on height y,
 * turned by yaw (radians), uniformly scaled; mirror = -1 flips it left/right (arrow signs).
 * collide: walls around the foot only (capped), never a roof to drive onto. */
static Vec3 g_brk_foot; /* place_model: where the prop really stands (LR models are not centred) and its size */
static f32 g_brk_footr = -1;
/* things removed from the generated island by hand (world x, z, radius): fence pieces by their middle, ripped props by their foot or
 * their middle - the way into the pirates' base from the south (round 36): two palisade pieces, the barrel, a palm */
static const f32 k_user_clear[][3] = {{-1353.0f, -120.0f, 7.0f}, {-1380.0f, -130.0f, 7.5f}, {-1374.0f, -307.0f, 7.5f}, {-1347.0f, -121.0f, 2.5f}, {-1373.0f, -132.0f, 3.0f},
                                     {-1317.0f, -53.0f, 3.0f}, /* (round 42: the palm whose leaves lay on the hideout's top platform) */
                                     {-1305.9f, -54.5f, 2.0f}, /* (the palm whose leaves hung in the view from the minigun) */
                                     {-1271.0f, -92.0f, 3.0f}, /* (round 45: the palm whose crown filled the east sniper tower) */
                                     {-1833.0f, 285.0f, 6.0f}, /* (round 55f: the barrel + boxes on the volcano plateau - one got stuck in them) */
                                     {-1198.0f, 50.0f, 34.0f}, /* (round 69: Robin Hood's tree - the palms round it) */
                                     {-2147.0f, 36.0f, 3.0f},
                                     {-1727.0f, -106.0f, 5.0f},
                                     {-1567.6f, -463.4f, 2.5f}, {-1567.6f, -439.4f, 2.5f}, {-1560.2f, -426.3f, 2.5f}}; /* (20-12: the 3 palms on the grass by
                                                                                      * the harbour bridge, round -1568 -451) */ /* (18-12: the palm whose crown hung in front of the painted sign) */ /* (16-12: the street lamp in front of the number plate shop) */ /* (round 55f: the barrel + boxes on the volcano plateau - one got stuck in them) */
#define N_RCLEAR 29
static f32 g_rclear_x[N_RCLEAR] = {1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f}, g_rclear_z[N_RCLEAR] = {1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f, 1e9f}, g_rclear_r[N_RCLEAR]; /* round 60: the jump ramp's ground (no props,
                                                                                     * palms, lamps); round 62: the barracks' */
static int sky_blocks(f32 x, f32 z, f32 top, f32 r); /* (gen/skyramp.c: under the sky ramp's deck) */
static void sky_check(void);
static void sky_walkers(void);
static void sky_seg(Vec3 a, Vec3 b, f32 hw);
/* (gen/skyramp.c, used by gen/parkhouse.c and gen/buildings.c too) */
#define SKY_HW 9.5f     /* the deck's half width (lanes 6.5 out from the middle) */
#define SKY_ZL (-37.5f) /* where it leaves the roof: local z of its middle on the west side */
static int g_nsky;

static int g_skip_clear; /* (the Ice Planet up in the sky: the player's clearings are for things on the ground below) */
static int pk_in(f32 wx, f32 wz);
static int cem_in(f32 wx, f32 wz, f32 margin); /* (gen/cemetery.c) */
/* the pavement from the road by the fish stand, past the café, down to the beach promenade (world x, z; buildings.c beach_path) */
static const f32 k_bpath[][2] = {{-1462.0f, 136.0f}, {-1425.0f, 176.0f}, {-1440.0f, 225.0f}, {-1440.0f, 262.0f}, {-1331.0f, 386.0f}};
#define N_BPATH ((int)(sizeof k_bpath / sizeof k_bpath[0]))
/* its side path: from the corner of the cemetery's path to the middle of the last stretch */
static const f32 k_bpath2[2][2] = {{-1367.8f, 261.8f}, {-1400.0f, 308.0f}};
static f32 bpath_dist(f32 wx, f32 wz) {
    f32 best = 1e9f;
    for (int i = 0; i < N_BPATH; i++) { /* (the last one: the side path) */
        const f32 *p = i + 1 < N_BPATH ? k_bpath[i] : k_bpath2[0], *q = i + 1 < N_BPATH ? k_bpath[i + 1] : k_bpath2[1];
        f32 ax = p[0], az = p[1], sx = q[0] - ax, sz = q[1] - az;
        f32 t = CLAMP(((wx - ax) * sx + (wz - az) * sz) / (sx * sx + sz * sz), 0.0f, 1.0f), dx = ax + sx * t - wx, dz = az + sz * t - wz;
        best = MIN(best, sqrtf(dx * dx + dz * dz));
    }
    return best;
}
static int user_cleared(f32 wx, f32 wz) {
    if (!g_skip_clear && bpath_dist(wx, wz) < (wz > 195.0f ? 8.5f : 5.0f)) return 1; /* (no palms on that pavement) */
    if (g_skip_clear) return 0;
    if (cem_in(wx, wz, 9.0f)) return 1;
    if (pk_in(wx, wz)) return 1; /* 16-12: the car park house's ground */
    if (sky_blocks(wx, wz, -1e9f, 1.0f)) return 1; /* 18-12: under the sky ramp's low end */
    for (int k = 0; k < N_RCLEAR; k++)
        if ((wx - g_rclear_x[k]) * (wx - g_rclear_x[k]) + (wz - g_rclear_z[k]) * (wz - g_rclear_z[k]) < g_rclear_r[k] * g_rclear_r[k]) return 1;
    for (int k = 0; k < (int)(sizeof k_user_clear / sizeof *k_user_clear); k++) {
        f32 dx = wx - k_user_clear[k][0], dz = wz - k_user_clear[k][1];
        if (dx * dx + dz * dz < k_user_clear[k][2] * k_user_clear[k][2]) return 1;
    }
    return 0;
}

static f32 bch_lift(f32 x, f32 z), bch_t(f32 x, f32 z); /* (gen/beach.c) */
static f32 *g_hold; /* the heights before the beach (only while the island is made) */
static int g_bch_old; /* 1: isl_h gives those */
static void place_model(Model *m, f32 sc, Vec3 o, f32 x, f32 z, f32 y, f32 yaw, f32 mirror, int collide) {
    if (!m) return;
    if (g_bch_old) { /* scattered things: kept off the beach (but its upper edge), lifted onto the raised sand */
        f32 t = bch_t(x, z);
        if (t > 0.08f && t < 1.6f) return;
        y += bch_lift(x, z);
    }
    Foot f = model_foot(m);
    g_brk_foot = v3(o.x + x, y + 1.0f, o.z + z);
    g_brk_footr = MIN(6.0f, MAX(f.hx, f.hz) * sc);
    f32 c = cosf(yaw), s = sinf(yaw), mx = mirror * sc;
    /* model point (px,pz) -> world: (c*mx*px + s*sc*pz, -s*mx*px + c*sc*pz) */
    f32 fx = c * mx * f.cx + s * sc * f.cz, fz = -s * mx * f.cx + c * sc * f.cz;
    Vec3 p = v3(o.x + x - fx, y - m->h->bmin[1] * sc, o.z + z - fz);
    Mat4 xf = {{c * mx, 0, -s * mx, 0, 0, sc, 0, 0, s * sc, 0, c * sc, 0, p.x, p.y, p.z, 1}};
    f32 bx = (m->h->bmin[0] + m->h->bmax[0]) * 0.5f, by = (m->h->bmin[1] + m->h->bmax[1]) * 0.5f,
        bz = (m->h->bmin[2] + m->h->bmax[2]) * 0.5f;
    Vec3 bc = m4_point(&xf, v3(bx, by, bz));
    if (user_cleared(o.x + x, o.z + z) || user_cleared(bc.x, bc.z)) return; /* (removed by hand) */
    f32 ex = m->h->bmax[0] - m->h->bmin[0], ey = m->h->bmax[1] - m->h->bmin[1], ez = m->h->bmax[2] - m->h->bmin[2];
    if (!g_skip_clear && sky_blocks(bc.x, bc.z, p.y + m->h->bmax[1] * sc, MIN(42.0f, 0.5f * MAX(ex, ez) * sc))) { /* 18-12: in the sky ramp's way */
        if (plat_getenv("BRW_SITES")) LOG("sky ramp: cleared %s at %.0f %.0f", m->name ? m->name : "?", bc.x, bc.z);
        return;
    }
    add_inst(m, xf, bc, 0.5f * sc * sqrtf(ex * ex + ey * ey + ez * ez));
    if (!collide) return;
    if (collide == 2) { /* walk-on model (hideout on stilts): every triangle collides */
        f32 ps = 1.0f / (f32)(1 << m->h->pos_frac);
        /* ladders (texture name with "ladder"): each connected strip becomes a climbable ladder */
        for (int p = 0; p < m->h->nparts; p++) {
            const BrmPart *pt = &m->parts[p];
            if (pt->mat >= m->h->nmats || !strstr(m->mats[pt->mat].tex, "ladder")) continue;
            int grp[256];
            int ntri = (int)MIN(pt->count / 3, 256u);
            for (int a = 0; a < ntri; a++) grp[a] = a;
            for (int it = 0; it < 8; it++) /* merge triangles sharing a corner (tiny union-find by relaxation) */
                for (int a = 0; a < ntri; a++)
                    for (int b = a + 1; b < ntri; b++) {
                        int share = 0;
                        for (int i = 0; i < 3 && !share; i++)
                            for (int j = 0; j < 3 && !share; j++) {
                                const BrmVert *va = &m->verts[m->idx[pt->first + a * 3 + i]], *vb = &m->verts[m->idx[pt->first + b * 3 + j]];
                                share = abs(va->pos[0] - vb->pos[0]) + abs(va->pos[1] - vb->pos[1]) + abs(va->pos[2] - vb->pos[2]) < 8;
                            }
                        if (share) {
                            int g = MIN(grp[a], grp[b]);
                            grp[a] = grp[b] = g;
                        }
                    }
            for (int g = 0; g < ntri && g_w->nlad < 48; g++) {
                f32 ylo = 1e30f, yhi = -1e30f;
                Vec3 lo = v3(0, 0, 0), hi = v3(0, 0, 0), lmin = v3(1e30f, 0, 1e30f), lmax = v3(-1e30f, 0, -1e30f);
                Vec3 hmin = v3(1e30f, 0, 1e30f), hmax = v3(-1e30f, 0, -1e30f);
                int nlo = 0, nhi = 0, any = 0;
                for (int a = 0; a < ntri; a++) if (grp[a] == g) for (int i = 0; i < 3; i++) {
                    const BrmVert *v = &m->verts[m->idx[pt->first + a * 3 + i]];
                    ylo = MIN(ylo, v->pos[1] * ps); yhi = MAX(yhi, v->pos[1] * ps); any = 1;
                }
                if (!any || yhi - ylo < 3.0f) continue;
                for (int a = 0; a < ntri; a++) if (grp[a] == g) for (int i = 0; i < 3; i++) {
                    const BrmVert *v = &m->verts[m->idx[pt->first + a * 3 + i]];
                    Vec3 q = v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps);
                    if (q.y < ylo + 1.0f) { lo = v3_add(lo, q); nlo++; lmin = v3(MIN(lmin.x, q.x), 0, MIN(lmin.z, q.z)); lmax = v3(MAX(lmax.x, q.x), 0, MAX(lmax.z, q.z)); }
                    if (q.y > yhi - 1.0f) { hi = v3_add(hi, q); nhi++; hmin = v3(MIN(hmin.x, q.x), 0, MIN(hmin.z, q.z)); hmax = v3(MAX(hmax.x, q.x), 0, MAX(hmax.z, q.z)); }
                }
                /* the middle of the ladder across (the box of its ends - the average leaned to whichever rail had more corners,
                 * and the other side of the ladder could not be grabbed) */
                lo = v3((lmin.x + lmax.x) * 0.5f, lo.y / nlo, (lmin.z + lmax.z) * 0.5f);
                hi = v3((hmin.x + hmax.x) * 0.5f, hi.y / nhi, (hmin.z + hmax.z) * 0.5f);
                f32 hw = 0.5f * sc * sqrtf((lmax.x - lmin.x) * (lmax.x - lmin.x) + (lmax.z - lmin.z) * (lmax.z - lmin.z));
                Vec3 b = m4_point(&xf, lo), tp = m4_point(&xf, hi);
                Vec3 out = v3(b.x - tp.x, 0, b.z - tp.z);
                if (v3_len(out) < 0.1f) out = v3(c, 0, -s);
                int L = g_w->nlad++;
                g_w->lad_bot[L] = b;
                g_w->lad_top[L] = tp;
                g_w->lad_out[L] = v3_norm(out);
                g_w->lad_hw[L] = hw;
                if (plat_getenv("BRW_SITES"))
                    LOG("ladder %d: %.0f %.1f %.0f -> %.0f %.1f %.0f (half width %.1f)", L, b.x, b.y, b.z, tp.x, tp.y, tp.z, hw);
            }
        }
        for (u32 i = 0; i + 2 < m->h->nidx; i += 3) {
            Vec3 t[3];
            for (int k = 0; k < 3; k++) {
                const BrmVert *v = &m->verts[m->idx[i + k]];
                t[k] = m4_point(&xf, v3(v->pos[0] * ps, v->pos[1] * ps, v->pos[2] * ps));
            }
            Vec3 n = v3_cross(v3_sub(t[1], t[0]), v3_sub(t[2], t[0]));
            f32 nl = v3_len(n);
            if (nl < 1e-4f) continue;
            if (g_ncv + 3 > MAX_CV || g_nct + 1 > MAX_CT) return;
            if (fabsf(n.y / nl) <= 0.5f) { /* wall: lower its top edge so low lips/steps can be walked over */
                f32 y0 = MIN(t[0].y, MIN(t[1].y, t[2].y)), y1 = MAX(t[0].y, MAX(t[1].y, t[2].y));
                if (y1 - y0 < 1.6f) continue;
                for (int k = 0; k < 3; k++)
                    if (t[k].y > y1 - 0.01f) t[k].y -= 1.2f;
            }
            g_ct[g_nct].a = cv_add(t[0]);
            g_ct[g_nct].b = cv_add(t[1]);
            g_ct[g_nct].c = cv_add(t[2]);
            g_ct[g_nct].surf = fabsf(n.y / nl) > 0.5f ? S_ROAD : S_WALL;
            g_nct++;
        }
        return;
    }
    f32 hx = MIN(f.hx * 0.8f, 8.0f / sc), hz = MIN(f.hz * 0.8f, 8.0f / sc);
    f32 hgt = MIN(ey * sc, 14.0f);
    if (hx * sc < 0.5f || hz * sc < 0.5f || hgt < 2.0f) return;
    Vec3 k[4];
    for (int i = 0; i < 4; i++) {
        f32 px = f.cx + ((i == 1 || i == 2) ? hx : -hx), pz = f.cz + ((i >= 2) ? hz : -hz);
        k[i] = m4_point(&xf, v3(px, m->h->bmin[1], pz));
        k[i].y = y;
    }
    for (int i = 0; i < 4; i++) {
        Vec3 a0 = k[i], a1 = k[(i + 1) & 3];
        cquad(a0, v3(a0.x, y + hgt, a0.z), v3(a1.x, y + hgt, a1.z), a1, S_WALL);
    }
}

/* ripped prop at block-local (x,z), random 90-degree yaw, wall collision around its foot */
static void brk_begin(void);
static void brk_end(f32 r);
static int g_brk_kind;
static void prop(Vec3 o, int which, f32 x, f32 z) {
    if (!g_nprops) return;
    Model *m = g_props[which % g_nprops];
    if (!m) return;
    int small = T && T->style == ST_PIRATE && which % g_nprops <= 1; /* the pirate barrel and the stack of crates */
    if (small) brk_begin();
    place_model(m, g_prop_scale[which % g_nprops], o, x, z, g_by, (f32)(rnd() & 3) * 1.5707963f, 1.0f, 1);
    if (small) {
        g_brk_kind = which % g_nprops == 0 ? 2 : 1;
        brk_end(2.5f);
    }
}


static void set_theme(const Theme *t) {
    T = t;
    t_road = texcache_get(t->road);
    t_ground = texcache_get(t->ground);
    t_wall = texcache_get(t->wall);
    t_roof = texcache_get(t->roof);
    t_studs = texcache_get("gamedata/common/adnubint.brt");
    t_grass = texcache_get("gamedata/racec0r0/rkgrass.brt");
    t_window = texcache_get("gamedata/racec0r1/a1wndow.brt");
    t_door = texcache_get("gamedata/racec0r1/a1door.brt");
    t_planks = texcache_get("gamedata/racec0r1/ig_logs2.brt");
    t_water = texcache_get("gamedata/racec0r1/titwat2.brt");
    t_cliff = texcache_get("gamedata/racec0r1/plnwal2.brt");
    t_house = texcache_get("gamedata/racec0r1/ig_wall.brt"); /* imperial plaster with yellow corner bricks */
    if (t->style == ST_PIRATE) {
        g_m_forbid = model_load(g_a, g_root, "gamedata/racec2r1/forbid.brm");   /* pirate hideout on stilts */
        if (g_m_forbid) { /* our copy: without its own Jolly Roger (we put the big flag on the roof) and 3 % lighter (it was very black) */
            const Model *b0 = g_m_forbid;
            Model *m = (Model *)arena_alloc(g_a, sizeof *m, 8);
            BrmVert *v = (BrmVert *)arena_alloc(g_a, sizeof(BrmVert) * b0->h->nverts, 32);
            BrmPart *pt = (BrmPart *)arena_alloc(g_a, sizeof(BrmPart) * b0->h->nparts, 4);
            if (m && v && pt) {
                *m = *b0;
                memcpy(v, b0->verts, sizeof(BrmVert) * b0->h->nverts);
                for (u32 i = 0; i < b0->h->nverts; i++)
                    for (int c = 0; c < 3; c++) v[i].rgba[c] = (u8)MIN(255, v[i].rgba[c] * 103 / 100 + 1);
                memcpy(pt, b0->parts, sizeof(BrmPart) * b0->h->nparts);
                for (int i = 0; i < b0->h->nparts; i++)
                    if (pt[i].mat < b0->h->nmats && strstr(b0->mats[pt[i].mat].tex, "pspirflg")) pt[i].count = 0;
                m->verts = v;
                m->parts = pt;
                m->gpu = NULL;
                r_model_upload(m, g_a);
                g_m_forbid = m;
            }
        }
        if (g_m_forbid && plat_getenv("BRW_SITES")) LOG("forbid bbox x %.0f..%.0f z %.0f..%.0f y %.0f..%.0f", g_m_forbid->h->bmin[0], g_m_forbid->h->bmax[0], g_m_forbid->h->bmin[2], g_m_forbid->h->bmax[2], g_m_forbid->h->bmin[1], g_m_forbid->h->bmax[1]);
        static const char *pn[] = {"gamedata/racec0r1/palm00.brm", "gamedata/racec2r1/palm00.brm"};
        static const char *cn[6] = {"gamedata/racec0r1/boxes.brm", "gamedata/racec0r1/barrel.brm", "gamedata/racec0r1/barrel02.brm",
                                    "gamedata/racec0r1/cart01.brm", "gamedata/racec1r1/titches.brm", "gamedata/racec2r2/torch.brm"};
        static const f32 cs[6] = {0.26f, 0.3f, 0.3f, 0.4f, 0.45f, 0.28f};
        for (int i = 0; i < 6; i++) {
            g_clutter[i] = model_load(g_a, g_root, cn[i]);
            g_clutter_sc[i] = cs[i];
        }
        g_npalms = 0;
        for (int i = 0; i < 2; i++)
            if ((g_palms[g_npalms] = model_load(g_a, g_root, pn[i]))) g_npalms++;
        g_m_sign = model_load(g_a, g_root, "gamedata/racec0r1/rar01.brm");      /* arrow sign */
        g_m_boxes = model_load(g_a, g_root, "gamedata/racec0r1/boxes.brm");
        g_m_cart = model_load(g_a, g_root, "gamedata/racec0r1/cart.brm");
        g_m_crane = model_load(g_a, g_root, "gamedata/racec0r1/crane.brm");
        g_m_cbase = model_load(g_a, g_root, "gamedata/racec0r1/cbase.brm");
    }
    g_nprops = 0;
    for (int i = 0; i < 6 && t->props[i]; i++) {
        Model *m = model_load(g_a, g_root, t->props[i]);
        if (!m) continue;
        /* small things (barrels, boxes, statues) come in LR's track scale: bring them to car scale */
        f32 hgt = m->h->bmax[1] - m->h->bmin[1];
        /* target heights in car-scale units (a car is ~5 high): LR draws these at track scale */
        f32 target = 1e9f;
        if (strstr(t->props[i], "barrel") || strstr(t->props[i], "boxes")) target = 5.0f;
        else if (strstr(t->props[i], "skulltwr") || strstr(t->props[i], "lookout")) target = 26.0f;
        else if (strstr(t->props[i], "crane")) target = 24.0f;
        g_prop_scale[g_nprops] = MIN(1.0f, target / hgt);
        g_props[g_nprops++] = m;
    }
}


/* textured quad on a facade, slightly proud of the wall */

/* LEGO Racers pirate-town house: plain painted walls, window/door textures from the
 * original track, red pitched roof (or crenellated fort top) */
/* 19-12 (2: every house had the same wall): a wall and a roof per house, picked by where it stands (no rnd(): the
 * rest of the island stays as it was). LR's own plaster still on about a quarter, the rest our own (tools/art/wall_*.png). */
static u32 g_house_roof; static u32 g_house_roof_rgb, g_house_win;
static u32 house_wall(Vec3 o, int fort) {
    Vec3 wp = g_cxf ? m4_point(g_cxf, o) : o;
    u32 h = (u32)(int)floorf(wp.x * 0.5f) * 73856093u ^ (u32)(int)floorf(wp.z * 0.5f) * 19349663u;
    h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
    static const int k_wall[12] = {-1, -1, -1, ART_W_BRICK1, ART_W_BRICK2, ART_W_BRICK3, ART_W_QUOINS, ART_W_TIMBER, ART_W_BOARDS, ART_W_BRICKW,
                                   ART_W_PLANKS, ART_W_STONE};
    static const u32 k_roof[4] = {0xC84030, 0xA05a32, 0x5a6e88, 0x6a8a4a}; /* red, brown, slate, moss green */
    int r = (int)((h >> 8) % 6);
    g_house_roof = r < 2 || fort ? t_roof : art_tex(ART_ROOF);
    if (!g_house_roof) g_house_roof = t_roof;
    g_house_roof_rgb = g_house_roof == t_roof ? 0xffffff : k_roof[(h >> 12) & 3];
    { /* 19-12 (3: the LR window picture was just more wall): one of three old windows of our own (tools/art/window_*) */
        static const int k_win[3] = {ART_WIN1, ART_WIN2, ART_WIN3};
        g_house_win = art_tex(k_win[(h >> 16) % 3]);
        if (!g_house_win) g_house_win = t_window;
    }
    int k = fort ? -1 : k_wall[h % 12];
    u32 t = k >= 0 ? art_tex(k) : 0;
    return t ? t : t_house;
}

/* 29-12: a town house built like the 1990s sets: a stone foot, corners in big blocks (or timber / patched plaster walls), windows in deep
 * frames with sills and lintels, a porch - with a balcony on it when there is a floor above - a cornice, a thick tiled roof with a ridge,
 * gables and a dormer. Looks vary by where it stands (no rnd()). */
enum { FRONT_PORCH, FRONT_DOOR, FRONT_SHOP }; /* the ground floor's middle: a porch / a door only / nothing (upstairs over a shop) */
static int g_front = FRONT_PORCH;
static int g_no_balcony; /* (Radio Bricks: its big sign hangs there) */
static void house_frame(MeshBuilder *mb, int art, f32 x0, f32 x1, f32 y0, f32 y1, f32 z, int d) { /* one window on the wall at z (facing d * z) */
    const u32 FR = 0xE4E0D2, SILL = 0x9A968A;
    int f = (d < 0 ? 4 : 8) | 3;
#define DZ(o) v3(0, 0, d < 0 ? z - (o) : z), v3(0, 0, d < 0 ? z : z + (o))
    const Vec3 za[2] = {DZ(0.45f)}, zb[2] = {DZ(0.6f)}, zc[2] = {DZ(0.95f)};
#undef DZ
    wall_pic(mb, art, x0, x1, y0, y1, z + d * 0.1f, d, 0xffffff, d < 0 ? 0.95f : 0.8f);
    face_box(mb, f, v3(x0 - 0.5f, y0, za[0].z), v3(x0, y1, za[1].z), FR), face_box(mb, f, v3(x1, y0, za[0].z), v3(x1 + 0.5f, y1, za[1].z), FR);
    face_box(mb, f | 16, v3(x0 - 0.8f, y1, zb[0].z), v3(x1 + 0.8f, y1 + 0.7f, zb[1].z), FR);
    face_box(mb, f | 16, v3(x0 - 0.9f, y0 - 0.55f, zc[0].z), v3(x1 + 0.9f, y0, zc[1].z), SILL);
}
static void house_side_window(MeshBuilder *mb, int art, f32 xw, int sd, f32 y0, f32 y1, f32 z) { /* the same on the wall at x xw (sd 1: facing +x) */
    const u32 FR = 0xE4E0D2, SILL = 0x9A968A;
    f32 x = xw + (sd ? 0.1f : -0.1f), o = sd ? 0.45f : -0.45f;
    int f = (sd ? 2 : 1) | 12;
    const Vec3 p[4] = {v3(x, y0, z - 2.1f), v3(x, y1, z - 2.1f), v3(x, y1, z + 2.1f), v3(x, y0, z + 2.1f)};
    mb_texture(mb, art_tex(art));
    if (sd) mb_quad_uv(mb, p[0], p[1], p[2], p[3], 0, 1, 1, 0, 0xffffff, 0.85f);
    else mb_quad_uv(mb, p[3], p[2], p[1], p[0], 0, 1, 1, 0, 0xffffff, 0.7f);
    mb_texture(mb, 0);
    for (int q = 0; q < 2; q++) face_box(mb, f, v3(MIN(x, x + o), y0, z + (q ? 2.1f : -2.6f)), v3(MAX(x, x + o), y1, z + (q ? 2.6f : -2.1f)), FR);
    face_box(mb, f | 16, v3(MIN(x, x + o), y1, z - 2.9f), v3(MAX(x, x + o), y1 + 0.7f, z + 2.9f), FR);
    face_box(mb, f | 16, v3(MIN(x, x + o * 1.8f), y0 - 0.55f, z - 2.9f), v3(MAX(x, x + o * 1.8f), y0, z + 2.9f), SILL);
}
static void house_quoins(MeshBuilder *mb, f32 x0, f32 z0, f32 x1, f32 z1, f32 y0, f32 y1, u32 rgb) { /* the corners: long and short blocks by turns */
    for (int c = 0; c < 4; c++) {
        f32 cx = c & 1 ? x1 : x0, cz = c & 2 ? z1 : z0;
        int f = (c & 1 ? 2 : 1) | (c & 2 ? 8 : 4);
        for (int k = 0; y0 + k * 1.9f + 1.8f < y1; k++) {
            f32 lx = k & 1 ? 2.6f : 1.4f, lz = k & 1 ? 1.4f : 2.6f, y = y0 + k * 1.9f;
            face_box(mb, f, v3(c & 1 ? cx - lx : cx - 0.25f, y, c & 2 ? cz - lz : cz - 0.25f), v3(c & 1 ? cx + 0.25f : cx + lx, y + 1.78f, c & 2 ? cz + 0.25f : cz + lz), rgb);
        }
    }
}
static void house_porch(MeshBuilder *mb, f32 xm, f32 z0, int balcony, u32 roof) {
    const u32 STONE = 0x9C988C, TRIM = 0xE4E0D2;
    f32 by = g_by, ph = balcony ? 9.4f : 7.8f; /* the posts' height */
    for (int s = -1; s <= 1; s += 2) {
        f32 x = xm + s * 3.4f;
        turned_at(mb, v3(x, by + 0.5f, z0 - 3.4f), 6, 0.75f, 0.75f, 0.7f, STONE, 1);
        turned_at(mb, v3(x, by + 1.2f, z0 - 3.4f), 6, 0.5f, 0.42f, ph - 1.2f, TRIM, 0);
        turned_at(mb, v3(x, by + ph, z0 - 3.4f), 6, 0.45f, 0.8f, 0.6f, TRIM, 1);
        mb_quad(mb, v3(xm + s * 2.9f, by + ph - 0.8f, z0 - 3.8f), v3(xm + s * 2.9f, by + ph + 0.6f, z0 - 3.8f), v3(xm + s * 1.2f, by + ph + 0.6f, z0 - 3.8f), v3(xm + s * 1.9f, by + ph + 0.1f, z0 - 3.8f), TRIM, 0.85f);
        cbox(v3(x - 0.7f, by, z0 - 4.0f), v3(x + 0.7f, by + 8.4f, z0 - 2.8f));
    }
    if (balcony) { /* a floor of planks on them, turned rails round it */
        f32 y = by + ph + 0.6f, x0 = xm - 4.6f, x1 = xm + 4.6f, zf = z0 - 4.4f;
        mb_box(mb, v3(x0, y, zf), v3(x1, y + 0.8f, z0), 0x7A5E3A);
        mb_quad(mb, v3(x0, y, zf), v3(x1, y, zf), v3(x1, y, z0), v3(x0, y, z0), 0x5E4A32, 0.6f);
        mb_box(mb, v3(x0, y + 2.9f, zf), v3(x1, y + 3.2f, zf + 0.4f), 0x5E4A32);
        for (int s = 0; s < 2; s++) { f32 x = s ? x1 - 0.4f : x0; mb_box(mb, v3(x, y + 2.9f, zf), v3(x + 0.4f, y + 3.2f, z0), 0x5E4A32), mb_box(mb, v3(x, y + 0.8f, zf), v3(x + 0.4f, y + 3.5f, zf + 0.4f), 0x5E4A32); }
        for (int k = 1; k < 9; k++) { f32 x = x0 + k * 1.02f; mb_quad(mb, v3(x - 0.16f, y + 0.8f, zf + 0.2f), v3(x - 0.16f, y + 2.9f, zf + 0.2f), v3(x + 0.16f, y + 2.9f, zf + 0.2f), v3(x + 0.16f, y + 0.8f, zf + 0.2f), 0x8A6A42, 0.9f); }
        for (int s = 0; s < 2; s++)
            for (int k = 1; k < 4; k++) { f32 x = s ? x1 - 0.2f : x0 + 0.2f, z = zf + k * 1.1f; mb_quad(mb, v3(x, y + 0.8f, z - 0.16f), v3(x, y + 2.9f, z - 0.16f), v3(x, y + 2.9f, z + 0.16f), v3(x, y + 0.8f, z + 0.16f), 0x8A6A42, 0.8f); }
    } else { /* a little tiled roof */
        mb_box(mb, v3(xm - 4.3f, by + 8.4f, z0 - 4.2f), v3(xm + 4.3f, by + 9.2f, z0), TRIM);
        mb_texture(mb, art_tex(ART_ROOF));
        mb_quad_uv(mb, v3(xm - 4.8f, by + 9.2f, z0 - 4.8f), v3(xm - 4.2f, by + 11.2f, z0), v3(xm + 4.2f, by + 11.2f, z0), v3(xm + 4.8f, by + 9.2f, z0 - 4.8f), 0, 0, 1.6f, 1, roof, 1.0f);
        mb_texture(mb, 0);
        for (int s = -1; s <= 1; s += 2) mb_quad(mb, v3(xm + s * 4.8f, by + 9.2f, z0 - 4.8f), v3(xm + s * 4.2f, by + 11.2f, z0), v3(xm + s * 4.2f, by + 9.2f, z0), v3(xm + s * 4.2f, by + 9.2f, z0), TRIM, 0.8f);
    }
    mb_box(mb, v3(xm - 4.6f, by - 0.6f, z0 - 4.6f), v3(xm + 4.6f, by + 0.5f, z0), STONE);
    mb_box(mb, v3(xm - 3.4f, by - 0.6f, z0 - 5.8f), v3(xm + 3.4f, by + 0.05f, z0 - 4.6f), 0x8A867A);
}
static void house_door(MeshBuilder *mb, f32 xm, f32 y, f32 z0) {
    wall_pic(mb, ART_DOOR, xm - 2.2f, xm + 2.2f, y, y + 7.8f, z0 - 0.12f, -1, 0xffffff, 1.0f);
    for (int s = 0; s < 2; s++) face_box(mb, 7, v3(xm + (s ? 2.2f : -2.8f), y, z0 - 0.4f), v3(xm + (s ? 2.8f : -2.2f), y + 7.8f, z0), 0xE4E0D2);
    face_box(mb, 23, v3(xm - 3.0f, y + 7.8f, z0 - 0.5f), v3(xm + 3.0f, y + 8.4f, z0), 0xE4E0D2);
}
static void house_roof(MeshBuilder *mb, f32 x0, f32 z0, f32 x1, f32 z1, f32 top, u32 rgb, u32 roof, int timber, int dormer) {
    const u32 TRIM = 0xE4E0D2, WOOD = 0x5E4A32, STONE = 0x9C988C;
    u32 dark = (roof >> 1 & 0x7f7f7f) + (roof >> 3 & 0x1f1f1f);
    f32 xm = (x0 + x1) * 0.5f, zm = (z0 + z1) * 0.5f, ov = 1.6f, ridge = top + (z1 - z0) * 0.5f;
    face_box(mb, 15, v3(x0 - 0.7f, top - 0.7f, z0 - 0.7f), v3(x1 + 0.7f, top, z1 + 0.7f), TRIM); /* the cornice on small blocks */
    for (f32 x = x0 + 1.0f; x < x1 - 1.0f; x += 2.9f) face_box(mb, 6, v3(x, top - 1.5f, z0 - 0.6f), v3(x + 1.0f, top - 0.7f, z0), TRIM);
    Vec3 a0 = v3(x0 - ov, top - 0.6f, z0 - ov), a1 = v3(x1 + ov, top - 0.6f, z0 - ov), b0 = v3(x0 - ov, ridge, zm), b1 = v3(x1 + ov, ridge, zm);
    Vec3 c0 = v3(x0 - ov, top - 0.6f, z1 + ov), c1 = v3(x1 + ov, top - 0.6f, z1 + ov), dn = v3(0, -0.6f, 0);
    mb_texture(mb, art_tex(ART_ROOF));
    mb_quad_uv(mb, a0, b0, b1, a1, 0, 0, (x1 - x0) / 7.0f, 2.6f, roof, 1.0f);
    mb_quad_uv(mb, c1, b1, b0, c0, 0, 0, (x1 - x0) / 7.0f, 2.6f, roof, 0.75f);
    mb_texture(mb, 0);
    mb_quad(mb, v3_add(a0, dn), a0, a1, v3_add(a1, dn), dark, 0.9f), mb_quad(mb, v3_add(c1, dn), c1, c0, v3_add(c0, dn), dark, 0.7f);
    for (int e = 0; e < 2; e++) { /* the gable ends: white boards along the slopes, two beams in the wall */
        Vec3 a = e ? a1 : a0, b = e ? b1 : b0, c = e ? c1 : c0;
        f32 x = e ? x1 : x0;
        mb_quad(mb, v3_add(a, v3_scale(dn, 1.8f)), a, b, v3_add(b, v3_scale(dn, 1.8f)), TRIM, 0.85f), mb_quad(mb, v3_add(b, v3_scale(dn, 1.8f)), b, c, v3_add(c, v3_scale(dn, 1.8f)), TRIM, 0.8f);
        mb_quad(mb, v3(x, top, z0), v3(x, ridge - 0.4f, zm), v3(x, ridge - 0.4f, zm), v3(x, top, z1), rgb, e ? 0.82f : 0.62f);
        if (timber) {
            mb_box(mb, v3(x - 0.2f, top, zm - 0.4f), v3(x + 0.2f, ridge - 1.0f, zm + 0.4f), WOOD);
            mb_box(mb, v3(x - 0.2f, top + (ridge - top) * 0.45f, zm - (z1 - z0) * 0.24f), v3(x + 0.2f, top + (ridge - top) * 0.45f + 0.7f, zm + (z1 - z0) * 0.24f), WOOD);
        } else { /* a round attic window */
            f32 y = top + (ridge - top) * 0.38f, o = e ? 0.12f : -0.12f;
            for (int k = 0; k < 8; k++) {
                f32 q0 = k * 0.7853982f, q1 = q0 + 0.7853982f;
                mb_quad(mb, v3(x + o, y, zm), v3(x + o, y + sinf(q0) * 1.5f, zm + cosf(q0) * 1.5f), v3(x + o, y + sinf(q1) * 1.5f, zm + cosf(q1) * 1.5f), v3(x + o, y, zm), TRIM, 0.8f);
                mb_quad(mb, v3(x + o * 1.6f, y, zm), v3(x + o * 1.6f, y + sinf(q0) * 1.05f, zm + cosf(q0) * 1.05f), v3(x + o * 1.6f, y + sinf(q1) * 1.05f, zm + cosf(q1) * 1.05f), v3(x + o * 1.6f, y, zm), 0x2E3B44, k == 1 ? 1.5f : 1.0f);
            }
        }
    }
    mb_box(mb, v3(x0 - ov, ridge - 0.3f, zm - 0.5f), v3(x1 + ov, ridge + 0.35f, zm + 0.5f), dark);
    if (dormer) { /* the dormer in the front slope */
        f32 dx = xm, dz = z0 + 1.6f, dy = top + 1.0f, dh = 5.2f, dw = 3.0f, r = dy + dh + 2.4f;
        face_box(mb, 7, v3(dx - dw, dy, dz), v3(dx + dw, dy + dh, zm), rgb);
        house_frame(mb, ART_HOUSEWIN, dx - 1.8f, dx + 1.8f, dy + 1.2f, dy + 4.6f, dz, -1);
        mb_quad(mb, v3(dx - dw, dy + dh, dz), v3(dx, r, dz), v3(dx, r, dz), v3(dx + dw, dy + dh, dz), TRIM, 0.95f);
        mb_texture(mb, art_tex(ART_ROOF));
        mb_quad_uv(mb, v3(dx - dw - 0.7f, dy + dh - 0.5f, dz - 0.8f), v3(dx, r + 0.1f, dz - 0.8f), v3(dx, r + 0.1f, zm), v3(dx - dw - 0.7f, dy + dh - 0.5f, zm), 0, 0, 1.2f, 0.8f, roof, 0.8f);
        mb_quad_uv(mb, v3(dx + dw + 0.7f, dy + dh - 0.5f, zm), v3(dx, r + 0.1f, zm), v3(dx, r + 0.1f, dz - 0.8f), v3(dx + dw + 0.7f, dy + dh - 0.5f, dz - 0.8f), 0, 0, 1.2f, 0.8f, roof, 0.92f);
        mb_texture(mb, 0);
    }
    art_box(mb, ART_BRICKS, v3(x1 - 6, top, zm + 1), v3(x1 - 2.6f, ridge + 3.2f, zm + 4), 0x8E4A36, 4.0f);
    mb_box(mb, v3(x1 - 6.4f, ridge + 3.2f, zm + 0.6f), v3(x1 - 2.2f, ridge + 3.9f, zm + 4.4f), STONE);
    for (int k = 0; k < 2; k++) turned_at(mb, v3(x1 - 5.2f + k * 1.8f, ridge + 3.9f, zm + 2.5f), 6, 0.55f, 0.45f, 1.3f, 0xA0583C, 0);
    roof_coll(a0, a1, b0, b1, c0, c1, x0, x1, top, z0, z1, zm);
}
static void town_house(MeshBuilder *mb, f32 x0, f32 z0, f32 x1, f32 z1, int floors, u32 rgb) {
    const f32 FH = 11.0f; /* tall storeys: room for interiors (figure ~5 high) */
    const u32 STONE = 0x9C988C, BLOCK = 0xC2A878, TRIM = 0xE4E0D2, WOOD = 0x5E4A32;
    static const u32 k_roof[4] = {0x9C3A28, 0x84503A, 0x56636F, 0x5C6B46}; /* red, brown, slate, moss green */
    static const int k_win[3] = {ART_HOUSEWIN, ART_WIN1, ART_WIN3};
    Vec3 wp = g_cxf ? m4_point(g_cxf, v3(0, 0, 0)) : v3(0, 0, 0);
    u32 h = (u32)(int)floorf(wp.x * 0.5f) * 73856093u ^ (u32)(int)floorf(wp.z * 0.5f) * 19349663u;
    h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
    u32 wt = house_wall(v3(0, 0, 0), 0), roof = k_roof[(h >> 12) & 3];
    int look = (int)(h % 3), art = k_win[(h >> 16) % 3]; /* 0 plain with blocks at the corners, 1 one of the old walls, 2 stone below, timber above */
    f32 by = g_by, top = by + floors * FH, xm = (x0 + x1) * 0.5f, zm = (z0 + z1) * 0.5f, W = x1 - x0;
    if (look == 2 && floors < 2) look = 1;
    int cols = W < 20.0f ? 0 : W > 36.0f ? 2 : 1, porch = g_front == FRONT_PORCH, bal = porch && floors > 1 && !g_no_balcony;
    f32 sp = W / (cols * 2 + 1.25f);
    cbox(v3(x0, by, z0), v3(x1, top, z1));
    if (look == 2) { /* (the upper floors a little out over the lower one, on beam ends) */
        art_box(mb, ART_W_STONE, v3(x0, by, z0), v3(x1, by + FH, z1), 0xB4AFA2, 9.0f);
        tbox(mb, art_tex(ART_W_TIMBER), v3(x0 - 0.5f, by + FH, z0 - 0.5f), v3(x1 + 0.5f, top, z1 + 0.5f), 0xF2E8D2, FH);
        mb_texture(mb, 0);
        for (f32 x = x0 + 1.0f; x < x1; x += 3.0f) face_box(mb, 7, v3(x, by + FH - 0.7f, z0 - 0.9f), v3(x + 0.7f, by + FH, z0), WOOD);
    } else if (look == 1) {
        tbox(mb, wt, v3(x0, by, z0), v3(x1, top, z1), rgb, FH);
        mb_texture(mb, 0);
    } else {
        art_box(mb, ART_SURF_PLASTER, v3(x0, by, z0), v3(x1, top, z1), rgb, 14.0f);
        house_quoins(mb, x0, z0, x1, z1, by + 1.6f, top - 1.0f, BLOCK);
    }
    if (g_front != FRONT_SHOP) art_box(mb, ART_W_STONE, v3(x0 - 0.45f, by - 0.5f, z0 - 0.45f), v3(x1 + 0.45f, by + 1.6f, z1 + 0.45f), STONE, 6.0f);
    for (int f = 0; f < floors; f++) {
        f32 y0 = by + f * FH + 3.4f, y1 = y0 + 5.2f, o = look == 2 && f ? 0.5f : 0.0f;
        for (int k = -cols; k <= cols && W >= 20.0f; k++) {
            f32 x = xm + k * sp;
            int door = !k && ((!f && g_front != FRONT_SHOP) || (f == 1 && bal));
            if (!door) house_frame(mb, art, x - 2.1f, x + 2.1f, y0, y1, z0 - o, -1);
            if (k) house_frame(mb, art, x - 2.1f, x + 2.1f, y0, y1, z1 + o, 1);
            if (!door && !g_no_balcony && (h >> (f + 3) & 1)) { /* a flower box under it */
                face_box(mb, 23, v3(x - 2.0f, y0 - 1.3f, z0 - o - 1.4f), v3(x + 2.0f, y0 - 0.5f, z0 - o - 0.45f), WOOD);
                for (int q = 0; q < 4; q++) turned_at(mb, v3(x - 1.5f + q * 1.0f, y0 - 0.5f, z0 - o - 0.95f), 4, 0.5f, 0.1f, 0.75f + 0.2f * (q & 1), q & 1 ? 0xA8261C : 0x2C6238, 0);
            }
        }
        for (int sd = 0; sd < 2; sd++) /* the sides: two each */
            for (int k = -1; k <= 1; k += 2) house_side_window(mb, art, sd ? x1 + o : x0 - o, sd, y0, y1, zm + k * (z1 - z0) * 0.22f);
        if (f && look != 2) face_box(mb, 31, v3(x0 - 0.35f, by + f * FH - 0.3f, z0 - 0.35f), v3(x1 + 0.35f, by + f * FH + 0.4f, z1 + 0.35f), TRIM); /* a band between the floors */
    }
    if (g_front != FRONT_SHOP && W >= 20.0f) house_door(mb, xm, by + 0.5f, z0);
    if (porch) house_porch(mb, xm, z0, bal, roof);
    if (bal) house_door(mb, xm, by + 10.8f, z0 - (look == 2 ? 0.5f : 0.0f));
    f32 e = look == 2 ? 0.5f : 0.0f;
    house_roof(mb, x0 - e, z0 - e, x1 + e, z1 + e, top, look == 2 ? 0xE6DCC4 : rgb, roof, look != 0, W >= 20.0f && (floors == 1 || (h >> 20 & 1)) && !g_no_balcony);
}
/* a shack of old boards (the pirates' hideouts): crooked plank roof, a porch of poles, a door, a window with a shutter hanging, a stove pipe */
static void shack(MeshBuilder *mb, f32 x0, f32 z0, f32 x1, f32 z1) {
    const f32 H = 9.0f;
    const u32 POLE = 0x5E4A32, BOARD = 0xE8D4B0;
    f32 by = g_by, top = by + H, xm = (x0 + x1) * 0.5f, zm = (z0 + z1) * 0.5f, ridge = top + (z1 - z0) * 0.42f, ov = 1.8f;
    cbox(v3(x0, by, z0), v3(x1, top, z1));
    art_box(mb, ART_FENCE, v3(x0, by, z0), v3(x1, top, z1), BOARD, 7.0f);
    for (int c = 0; c < 4; c++) turned_at(mb, v3(c & 1 ? x1 : x0, by - 0.4f, c & 2 ? z1 : z0), 6, 0.62f, 0.5f, H + 0.6f, POLE, 0);
    art_box(mb, ART_FENCE, v3(x0 - 0.8f, by - 0.5f, z0 - 5.0f), v3(x1 + 0.8f, by + 0.1f, z0), 0xCDB890, 5.0f); /* the porch's floor, its poles and rail */
    cbox(v3(x0 - 0.8f, by - 0.5f, z0 - 5.0f), v3(x1 + 0.8f, by + 0.1f, z0));
    for (int k = 0; k < 4; k++) {
        f32 x = x0 + (x1 - x0) * (f32)k / 3.0f;
        turned_at(mb, v3(x, by - 3.6f, z0 - 4.6f), 6, 0.36f, 0.3f, k == 0 || k == 3 ? H + 3.2f : 5.9f, POLE, 1);
        if (k != 1 && k < 3) beam(mb, v3(x, by + 2.1f, z0 - 4.6f), v3(x0 + (x1 - x0) * (f32)(k + 1) / 3.0f, by + 1.9f, z0 - 4.6f), 0.16f, 0x8A6A42);
    }
    for (int k = 0; k < 3; k++) mb_box(mb, v3(xm - 2.2f, by - 1.3f - k * 0.95f, z0 - 6.2f - k * 1.1f), v3(xm + 2.2f, by - 1.0f - k * 0.95f, z0 - 5.0f - k * 1.1f), 0x7E6444); /* steps */
    wall_pic(mb, ART_DOOR, xm - 1.9f, xm + 1.9f, by + 0.1f, by + 7.0f, z0 - 0.12f, -1, 0xD8C8B0, 0.9f);
    house_frame(mb, ART_HOUSEWIN, x0 + 1.6f, x0 + 5.0f, by + 3.0f, by + 6.4f, z0, -1);
    { Vec3 c = v3(x0 + 5.9f, by + 4.6f, z0 - 0.3f); mb_quad(mb, v3(c.x - 0.6f, c.y - 1.9f, c.z), v3(c.x - 0.9f, c.y + 1.7f, c.z), v3(c.x + 0.6f, c.y + 1.9f, c.z), v3(c.x + 0.9f, c.y - 1.7f, c.z), 0x2C6238, 0.9f); }
    for (int sd = 0; sd < 2; sd++) house_side_window(mb, ART_HOUSEWIN, sd ? x1 : x0, sd, by + 3.0f, by + 6.6f, zm);
    Vec3 a0 = v3(x0 - ov, top - 0.7f, z0 - ov), a1 = v3(x1 + ov, top - 0.4f, z0 - ov), b0 = v3(x0 - ov, ridge, zm), b1 = v3(x1 + ov, ridge + 0.5f, zm);
    Vec3 c0 = v3(x0 - ov, top - 0.5f, z1 + ov), c1 = v3(x1 + ov, top - 0.7f, z1 + ov), p0 = v3(x0 - ov, top - 2.4f, z0 - 5.8f), p1 = v3(x1 + ov, top - 2.2f, z0 - 5.8f);
    mb_texture(mb, art_tex(ART_FENCE));
    mb_quad_uv(mb, a0, b0, b1, a1, 0, 0, 3.4f, 1.3f, 0xC2AC88, 1.0f), mb_quad_uv(mb, c1, b1, b0, c0, 0, 0, 3.4f, 1.3f, 0xC2AC88, 0.75f);
    mb_quad_uv(mb, p0, a0, a1, p1, 0.3f, 0, 3.7f, 0.6f, 0xAE9876, 1.0f);
    mb_quad_uv(mb, v3(x0, top, z0), v3(x0, ridge - 0.3f, zm), v3(x0, ridge - 0.3f, zm), v3(x0, top, z1), 0, 0, 1, 1, BOARD, 0.62f);
    mb_quad_uv(mb, v3(x1, top, z1), v3(x1, ridge - 0.3f, zm), v3(x1, ridge - 0.3f, zm), v3(x1, top, z0), 0, 0, 1, 1, BOARD, 0.82f);
    mb_texture(mb, 0);
    beam(mb, b0, b1, 0.35f, POLE), beam(mb, p0, p1, 0.2f, POLE), beam(mb, a0, b0, 0.2f, POLE), beam(mb, a1, b1, 0.2f, POLE), beam(mb, c0, b0, 0.2f, POLE), beam(mb, c1, b1, 0.2f, POLE);
    turned_at(mb, v3(x1 - 3.5f, top + 1.0f, zm + 2.5f), 6, 0.5f, 0.5f, 6.0f, 0x4A4D50, 0), turned_at(mb, v3(x1 - 3.5f, top + 7.3f, zm + 2.5f), 6, 0.95f, 0.1f, 0.7f, 0x3A3C3E, 0);
    roof_coll(a0, a1, b0, b1, c0, c1, x0, x1, top, z0, z1, zm);
}
static void colonial(MeshBuilder *mb, Vec3 o, f32 x0, f32 z0, f32 x1, f32 z1, int floors, u32 rgb, int fort) {
    if (!fort) { town_house(mb, x0, z0, x1, z1, floors, rgb); return; }
    const f32 FH = 11.0f; /* tall storeys: room for interiors (figure ~5 high) */
    f32 top = g_by + floors * FH, xm = (x0 + x1) * 0.5f, zm = (z0 + z1) * 0.5f;
    tbox(mb, house_wall(o, fort), v3(x0, g_by, z0), v3(x1, top, z1), rgb, FH);
    mb_texture(mb, 0);
    cbox(v3_add(o, v3(x0, g_by, z0)), v3_add(o, v3(x1, top, z1)));
    house_quoins(mb, x0, z0, x1, z1, g_by, top - 0.4f, 0x9C988C);
    for (int f = 0; f < floors; f++) {
        f32 y0 = g_by + f * FH + 3.0f, y1 = y0 + 5.0f;
        for (int k = -1; k <= 1; k++) {
            f32 x = xm + k * (x1 - x0) * 0.31f;
            house_frame(mb, ART_HOUSEWIN, x - 2.0f, x + 2.0f, y0, y1, z0, -1);
            if (k) house_frame(mb, ART_HOUSEWIN, x - 2.0f, x + 2.0f, y0, y1, z1, 1);
        }
        for (int sd = 0; sd < 2; sd++) house_side_window(mb, ART_HOUSEWIN, sd ? x1 : x0, sd, y0, y1, zm);
    }
    face_box(mb, 31, v3(x0 - 0.4f, g_by - 0.4f, z0 - 0.4f), v3(x1 + 0.4f, g_by + 0.5f, z1 + 0.4f), 0x9C988C);
    face_box(mb, 31, v3(x0 - 0.4f, top - 0.8f, z0 - 0.4f), v3(x1 + 0.4f, top, z1 + 0.4f), 0x9C988C);
    crenels(mb, x0, z0, x1, z1, top, rgb);
}

/* lot content per style */
/* ---- LEGO Town (80s/90s): flat-coloured bricks, black studded roofs, big glass fronts, signs ---- */

static Model *g_lamp; /* classic black street lamp */


/* a Chinese text: one quad centred on c, reading towards r (the viewer's right), h high (the characters' cell) */
static void sign_cjk(MeshBuilder *mb, const char *t, Vec3 c, Vec3 r, f32 h, u32 ink) {
    f32 u1, v1, asp;
    u32 tex = lang_sign_tex(t, &u1, &v1, &asp);
    if (!tex) return;
    Vec3 rr = v3_scale(r, h * asp * 0.5f), up = v3(0, h * 0.5f, 0);
    mb_texture(mb, tex);
    mb_quad_uv(mb, v3_sub(v3_add(c, rr), up), v3_add(v3_add(c, rr), up), v3_add(v3_sub(c, rr), up), v3_sub(v3_sub(c, rr), up), u1, v1, 0, 0, ink, 1.0f);
    mb_texture(mb, 0);
}

static void add_post(Vec3 local, f32 dir_x, f32 dir_z, int role, int group, int armed);
#define GROUP_BLACKTRON_W 20 /* (= GROUP_BLACKTRON in peds.h: Blacktron's guards in the Ice Planet's cave) */
static int g_next_group;
/* every shop its own group (attack one shop: only that one is angry). 0..15: gangs/market, 2..10 and 16..63 shops */
static int shop_group(void) {
    int g = g_next_group++; /* (16-12: 11..20 are the fixed groups - knights 11, pirates 12, ... desert 17, Basil 18, Ice Planet 19,
        * Blacktron 20; a shop that got 17 or 18 had the pharaoh / Basil's men as its people: the radio host, the club's crowd) */
    if (g_next_group == 11) g_next_group = 21;
    if (g_next_group > 63) g_next_group = 21;
    if (plat_getenv("BRW_LOGGROUPS")) LOG("shop group %d", g);
    return g;
}


/* breakable props: remember the instance and the collision triangles added since brk_begin() */
static int g_brk_t0, g_brk_i0;
/* g_brk_kind - next brk_end: 1 = can be picked up and thrown, 2 = a barrel (blows up a car it hits) */
static void brk_begin(void) { g_brk_t0 = g_nct; g_brk_i0 = g_w->ninst; g_brk_footr = -1; }
static void brk_end(f32 r) {
    int kind = g_brk_kind;
    g_brk_kind = 0;
    if (g_w->nbrk >= 1600 || g_w->ninst <= g_brk_i0) return;
    int k = g_w->nbrk++;
    g_w->brk[k].kind = kind;
    g_w->brk[k].inst = g_w->ninst - 1;
    g_w->brk[k].p = g_w->inst[g_w->ninst - 1].pos;
    g_w->brk[k].r = r;
    if (g_brk_footr >= 0) { /* a ripped model: smash it where it stands, as big as its foot (the car hit its walls first) */
        g_w->brk[k].p = v3(g_brk_foot.x, MAX(g_brk_foot.y, g_w->brk[k].p.y - 4.0f), g_brk_foot.z);
        g_w->brk[k].r = MAX(r, g_brk_footr);
    }
    g_w->brk[k].t0 = g_brk_t0;
    g_w->brk[k].nt = g_nct - g_brk_t0;
    g_w->brk[k].wait = 0;
}

static Model *g_bench; /* park bench: seat at BENCH_SEAT, back towards +z */
static Model *g_party_cab; /* round 72: the party house's speakers (breakable) */
static Model *g_rs_mic, *g_rs_pc, *g_rs_spk, *g_rs_grate, *g_rs_planks; /* 16-12: Radio Bricks' studio props (breakable) and its barricade */
static Model *g_cafe_table[4], *g_cafe_chair; /* the cafe terrace: table + parasol (4 colours), chair (back at +x) */
#define BENCH_SEAT 1.9f
static Model *g_sprop[6]; /* hydrant, bin, mailbox, cone, barrel, crate: small things a car can smash */
/* big decorative bricks like the car builder's special pieces: a flame brick (gives light), a knight's shield
 * brick, flag poles in five colours (procedural, LEGO colours) */
static Model *g_bp_flame, *g_bp_shield[2], *g_bp_flag[5];
enum { BP_FLAME, BP_SHIELD, BP_FLAG };
/* 21-12: a brick from the car builder's library (LEGO Racers' bricks.bpl: parrot, treasure map, shields, sword,
 * admiral flag, pizza, computer, antennas ...) as a breakable prop. name/col: carbuild_brick_model; p: the middle of its foot
 * (world); f: the way its front faces (world x/z; the front = the side LR's builder shows first, local -z); sc: size, 1 = the
 * real brick (a stud = 1.6, like brick_prop); collide: a box round it */
static Model *bpl_model(const char *name, const char *col) {
    static struct { const char *n, *c; Model *m; } cache[24];
    static int nc;
    for (int i = 0; i < nc; i++) if (!strcmp(cache[i].n, name) && !strcmp(cache[i].c, col)) return cache[i].m;
    Model *m = !strcmp(name, "spizza") ? carbuild_brick_flat(g_a, name, col, 0.34f) : carbuild_brick_model(g_a, name, col); /* (the pizza: flat, 21-12) */
    if (nc >= 14) LOG("bpl_model: %s %s not in bpl_preload - add it there", name, col);
    if (m && nc < 24) cache[nc].n = name, cache[nc].c = col, cache[nc++].m = m;
    return m;
}
/* built before the island (21-12: the first sFlag was built in the middle of a town house's MeshBuilder - the house vanished): every
 * brick the generator places goes here */
static void bpl_preload(void) {
    static const char *const k[][2] = {{"L81423", "brown"}, {"SVv0003", "ltgray"}, {"SVv0003", "white"}, {"Salndsh", "dkgray"},
        {"SdsrtH3", "biege"}, {"Sprtprt", "black"}, {"s00017", "ltgray"}, {"sFlag", "white"}, {"sSWORD", "dkgray"},
        {"sa0010", "ltgray"}, {"sa0011", "ltgray"}, {"sadm_flg", "white"}, {"salnpst", "green"}, {"spizza", "yellow"}};
    for (int i = 0; i < (int)(sizeof k / sizeof k[0]); i++) bpl_model(k[i][0], k[i][1]);
}
static void bpl_prop(const char *name, const char *col, Vec3 p, Vec3 f, f32 sc, int collide) {
    Model *m = bpl_model(name, col);
    if (!m || g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) return;
    if (pk_in(p.x, p.z)) return; /* (the tavern that stood where the car park house is: its pizzas lay on the floor) */
    f32 fl = sqrtf(f.x * f.x + f.z * f.z);
    if (fl < 1e-4f) f = v3(0, 0, -1), fl = 1.0f;
    f32 c = -f.z / fl, s = -f.x / fl, k = 1.6f * sc; /* (local -z -> f) */
    f32 mx = (m->h->bmin[0] + m->h->bmax[0]) * 0.5f, mz = (m->h->bmin[2] + m->h->bmax[2]) * 0.5f;
    f32 ox = -k * (c * mx + s * mz), oz = -k * (-s * mx + c * mz);
    Mat4 xf = {{c * k, 0, -s * k, 0, 0, k, 0, 0, s * k, 0, c * k, 0, p.x + ox, p.y - m->h->bmin[1] * k, p.z + oz, 1}};
    f32 ex = (m->h->bmax[0] - m->h->bmin[0]) * k, ey = (m->h->bmax[1] - m->h->bmin[1]) * k, ez = (m->h->bmax[2] - m->h->bmin[2]) * k;
    brk_begin();
    add_inst(m, xf, v3(p.x, p.y + ey * 0.5f, p.z), 0.5f * sqrtf(ex * ex + ey * ey + ez * ez));
    if (collide) {
        f32 h = 0.35f * MAX(ex, ez);
        cbox(v3(p.x - h, p.y, p.z - h), v3(p.x + h, p.y + ey, p.z + h));
    }
    brk_end(MAX(1.2f, 0.5f * MAX(ex, ez)));
    if (plat_getenv("BRW_SITES")) LOG("brick %s at %.1f %.1f %.1f facing %.2f %.2f", name, p.x, p.y, p.z, f.x / fl, f.z / fl);
}
/* the same at site-local / frame-local point lp with local facing lf, through frame xf (NULL: world) */
static void bpl_prop_at(const Mat4 *xf, const char *name, const char *col, Vec3 lp, Vec3 lf, f32 sc, int collide) {
    if (!xf) { bpl_prop(name, col, lp, lf, sc, collide); return; }
    Vec3 p = m4_point(xf, lp), q = m4_point(xf, v3_add(lp, lf));
    if (plat_getenv("BRW_SITES")) LOG("bpl prop %s at %.1f %.1f %.1f", name, p.x, p.y, p.z);
    bpl_prop(name, col, p, v3_sub(q, p), sc, collide);
}
static void brick_prop(int type, Vec3 p, f32 yaw) {
    Model *m = type == BP_FLAME ? g_bp_flame : type == BP_SHIELD ? g_bp_shield[rnd() & 1] : g_bp_flag[rnd() % 5];
    if (!m || g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) return;
    if (plat_getenv("BRW_SITES")) LOG("brick prop %d at %.0f %.1f %.0f yaw %.2f", type, p.x, p.y, p.z, yaw);
    f32 c = cosf(yaw), sn = sinf(yaw);
    Mat4 xf = {{c, 0, -sn, 0, 0, 1, 0, 0, sn, 0, c, 0, p.x, p.y, p.z, 1}};
    brk_begin();
    add_inst(m, xf, v3_add(p, v3(0, type == BP_FLAG ? 5.5f : 2.5f, 0)), type == BP_FLAG ? 7.0f : 4.0f);
    f32 r = 1.6f;
    cbox(v3(p.x - r, p.y, p.z - r), v3(p.x + r, p.y + 3.8f, p.z + r));
    int nb = g_w->nbrk;
    brk_end(2.0f);
    if (type == BP_FLAME && g_w->nlamps < 700) { /* the flame lights up the night (unless it is smashed) */
        g_w->lamp_brk[g_w->nlamps] = (short)(g_w->nbrk > nb ? g_w->nbrk : 0);
        g_w->lamps[g_w->nlamps++] = v3_add(p, v3(0, 5.6f, 0));
    }
}

static Model *g_nest, *g_ladder, *g_lid; /* plank platform over the crow's nest, a 27-high wooden ladder */
static Model *g_fence[2]; /* low white picket fence, high wooden plank fence: 10 long along local x */
/* a fence from a to b (world, on the ground at a.y): 10-unit segments, each one can be smashed */
static int near_road_w(Vec3 p);
static f32 isl_h(f32 lx, f32 lz); /* (gen/roads.c) */
static Vec3 g_ic;             /* island centre */
static void fence_line(Vec3 a, Vec3 b, int high) {
    if (!g_fence[high]) return;
    Vec3 d = v3_sub(b, a);
    f32 len = sqrtf(d.x * d.x + d.z * d.z);
    int n = (int)(len / 10.0f);
    if (n < 1) return;
    f32 c = d.x / len, s = d.z / len, H = high ? 5.0f : 2.4f;
    for (int k = 0; k < n; k++) {
        if (g_w->nbrk >= 1590 || g_w->ninst >= MAX_INST - 50) return;
        Vec3 p0 = v3(a.x + c * 10.0f * k, a.y, a.z + s * 10.0f * k), p1 = v3(p0.x + c * 10.0f, a.y, p0.z + s * 10.0f);
        if (near_road_w(p0) || near_road_w(p1)) continue; /* never across a road or its pavement */
        if (user_cleared((p0.x + p1.x) * 0.5f, (p0.z + p1.z) * 0.5f)) continue;
        { /* round 40 (world check): every piece follows the ground at both its ends - before, the whole line took the
           * height of its first end and was buried in a slope (the palisade's east side lay 6.7 under the grass) or
           * floated over a dip. The given height wins where it is the ground's (a town's own floor, a fort's yard). */
            f32 t0 = (f32)k / (f32)n, t1 = (f32)(k + 1) / (f32)n;
            f32 g0 = a.y + (b.y - a.y) * t0, g1 = a.y + (b.y - a.y) * t1;
            f32 h0 = isl_h(p0.x - g_ic.x, p0.z - g_ic.z), h1 = isl_h(p1.x - g_ic.x, p1.z - g_ic.z);
            p0.y = h0 > g0 || g0 - h0 > 0.6f ? h0 : g0; /* (never below the ground: a garden fence lay in the grass) */
            p1.y = h1 > g1 || g1 - h1 > 0.6f ? h1 : g1;
            f32 up = 0; /* the ground between the ends (a levelled plot's square edge) must not come through it */
            for (int q = 1; q < 5; q++) {
                f32 t = q / 5.0f, hx = isl_h(p0.x + (p1.x - p0.x) * t - g_ic.x, p0.z + (p1.z - p0.z) * t - g_ic.z);
                up = MAX(up, hx - (p0.y + (p1.y - p0.y) * t));
            }
            up = MIN(up, 1.5f);
            p0.y += up, p1.y += up;
        }
        Mat4 xf = {{c, (p1.y - p0.y) / 10.0f, s, 0, 0, 1, 0, 0, -s, 0, c, 0, p0.x, p0.y, p0.z, 1}}; /* (sheared: posts stay upright) */
        brk_begin();
        add_inst(g_fence[high], xf, v3_add(v3_scale(v3_add(p0, p1), 0.5f), v3(0, H * 0.5f, 0)), 6.0f);
        cquad(p0, v3(p0.x, p0.y + H, p0.z), v3(p1.x, p1.y + H, p1.z), p1, 1);
        brk_end(3.5f);
        g_w->brk[g_w->nbrk - 1].p = v3_scale(v3_add(p0, p1), 0.5f); /* the middle of the segment */
    }
}

static void town_lamp(Vec3 o, f32 x, f32 z) {
    if (!g_lamp || g_w->nlamps >= 700 || user_cleared(o.x + x, o.z + z)) return;
    Vec3 p = v3_add(o, v3(x, g_by, z));
    if (plat_getenv("BRW_LAMPDBG")) LOG("lamp at %.0f %.0f", p.x, p.z);
    brk_begin();
    add_inst(g_lamp, m4_translate(p), v3_add(p, v3(0, 7, 0)), 8.0f);
    cbox(v3(p.x - 0.5f, p.y, p.z - 0.5f), v3(p.x + 0.5f, p.y + 10, p.z + 0.5f));
    int nb = g_w->nbrk;
    brk_end(1.5f);
    g_w->lamp_brk[g_w->nlamps] = (short)(g_w->nbrk > nb ? g_w->nbrk : 0); /* the post just registered (+1) */
    g_w->lamps[g_w->nlamps++] = v3_add(p, v3(0, 12.6f, 0));
}




/* round 69: the rope bridges between the high places (gen/bridges.c) - planned early so every railing knows where to open */
enum { BA_VOLC, BA_TOWN, BA_WITCH, BA_NEST, BA_ROBIN, BA_KEEP, BA_BASIL, BA_FORT, BA_N };
static Vec3 g_fpole, g_fpole_x; static int g_fpole_ok;
static Vec3 g_nest_a, g_nest_b; static int g_nest_ok, g_nest_lad0; /* round 69: the nest's top platform (its frame, ladders) for the railing */ /* the admirals' guard house roof: the pole's foot (world) + the house's local +x (buildings.c) */
static Vec3 g_ba_c[BA_N];                 /* the platform's middle (world), y = its floor */
static f32 g_ba_hx[BA_N], g_ba_hz[BA_N];  /* half size (round ones: hx = hz = radius) */
static int g_ba_round[BA_N], g_ba_ok[BA_N];
static const int k_bridges[][2] = {{BA_VOLC, BA_WITCH}, {BA_VOLC, BA_TOWN}, {BA_WITCH, BA_NEST}, {BA_NEST, BA_ROBIN}, {BA_ROBIN, BA_KEEP}, {BA_KEEP, BA_BASIL}, {BA_FORT, BA_NEST}, {BA_FORT, BA_TOWN}};
#define BRIDGE_HW 2.6f /* the deck's half width */
static int bridge_gap(int anchor, f32 wx, f32 wz) {
    if (anchor < 0 || anchor >= BA_N || !g_ba_ok[anchor]) return 0;
    for (int k = 0; k < (int)(sizeof k_bridges / sizeof *k_bridges); k++) {
        int o = k_bridges[k][0] == anchor ? k_bridges[k][1] : k_bridges[k][1] == anchor ? k_bridges[k][0] : -1;
        if (o < 0 || !g_ba_ok[o]) continue;
        f32 dx = g_ba_c[o].x - g_ba_c[anchor].x, dz = g_ba_c[o].z - g_ba_c[anchor].z, l = sqrtf(dx * dx + dz * dz);
        if (l < 1) continue;
        dx /= l, dz /= l;
        f32 px = wx - g_ba_c[anchor].x, pz = wz - g_ba_c[anchor].z;
        if (px * dx + pz * dz > 0 && fabsf(px * dz - pz * dx) < BRIDGE_HW + 1.2f) return 1;
    }
    return 0;
}
/* a tall ladder: the 27.5 ladder model stacked (one climb), foot at `foot` (world), facing out along `out` */
static void stack_ladder(Vec3 foot, Vec3 out, f32 height) {
    if (!g_ladder || g_w->nlad >= 48) return;
    int n = (int)ceilf(height / 27.5f);
    f32 k = height / (n * 27.5f), la = atan2f(out.z, out.x), c = cosf(-la - 1.5707963f), sn = sinf(-la - 1.5707963f);
    for (int i = 0; i < n; i++) {
        Mat4 lxf = {{c, 0, -sn, 0, 0, k, 0, 0, sn, 0, c, 0, foot.x, foot.y + i * 27.5f * k, foot.z, 1}};
        add_inst(g_ladder, lxf, v3_add(foot, v3(0, i * 27.5f * k + 14.0f * k, 0)), 16.0f * k);
    }
    int L = g_w->nlad++;
    g_w->lad_bot[L] = v3(foot.x + out.x * 0.4f, foot.y, foot.z + out.z * 0.4f);
    g_w->lad_top[L] = v3(foot.x - out.x * 1.5f, foot.y + height, foot.z - out.z * 1.5f);
    g_w->lad_out[L] = out;
}

#include "gen/knights.c"

/* =====================================================================
 * Pirate island - built the way LEGO Racers' pirate tracks are built:
 * a heightfield island of LEGO "raised baseplate" plateaus (flat tops, steep
 * rock sides), winding sandy roads cut into it as canyons with rock walls,
 * tunnels where the road goes under high rock, boardwalks along the harbour,
 * and classic 1990s LEGO Pirates buildings on the plateaus: an Eldorado-style
 * admiral's fortress, an imperial trading post, the yellow LEGO Racers town
 * houses and wooden pirate hideouts.
 * ===================================================================== */

#define ISL_HALF 630.0f
#define ISL_CX (-1640.0f) /* the island's centre (world x; z 0): where LEGO City's west district once ended */
#define PAINT_WX -1384.0f /* the paint shop (world x/z, the player's spot) and its half size */
#define PAINT_WZ -353.0f
#define PAINT_R 20.0f
static int g_paint_road = -1;
#define KS (ISL_HALF / 450.0f) /* island layout is designed in a 450-half space and scaled up */
#define BASE_HA 116.0f /* the pirates' palisade: half length along the base's x axis (74 until round 43) */
/* round 34: the knights' town and the desert town are part of the big island now (no bridges): their round grounds sit
 * on the coast, the island's terrain is levelled under them and blends out into the land round them (islet_blend) */
#define MINI_X 415.0f /* the knights' town on the east coast: centre (design space x), radius (world), ground level */
#define MINI_R 105.0f
#define MINI_Y 3.0f
#define DES_X 38.0f   /* the desert town on the north coast (design space centre; world about -1587, 442) */
#define DES_Z 316.0f
#define DES_Y 6.0f    /* its ground level */
/* the underground space base: a road branches off the ring road (design (262,-118) -> UG_E), an open ramp cut into
 * the ground turns into a concrete tunnel that runs down to a huge round cavern (centre UG_C, radius UG_R, floor UG_Y,
 * UG_H high) with a road round its edge and a LEGO Space base in the middle */
#define UG_EX 150.0f
#define UG_EZ (-120.0f)
#define UG_CX (-30.0f)
#define UG_CZ (-180.0f)
#define UG_R 105.0f
#define UG_Y (-34.0f)
#define UG_H 30.0f
#define UG_RW 11.0f /* ramp / tunnel half width */
#define UG_WALK_W 5.0f /* round 58: the pavement inside the cavern's round road */
#define ISL_CELL 6.0f
#define ISL_N 211 /* 2 * ISL_HALF / ISL_CELL + 1 */
#define ROAD_LANE 13.0f              /* carriageway half width: two wide lanes */
#define ROAD_WALK 7.0f               /* pavement (sidewalk) on each side: room for pedestrians */
#define ROAD_HW (ROAD_LANE + ROAD_WALK) /* total half width (carving, clearances) */
#define CURB_H 0.3f
#define TUN_H 42.0f /* tunnel arch height (13.5 -> 21 -> 42: a big cave through the volcano) */                  /* pavement kerb height */
#if defined(__3DS__) && !defined(BRW_N3DS)
#define TILE_CELLS 32 /* 18-12 (speed): a quarter of the terrain models, 4 draw calls each (7 x 7 tiles of 192). Not on PC/Wii: they see
                       * far, and a big tile next to a tunnel loses its coarse LOD model (the 3DS's fog ends before the LOD distance anyway) */
#else
#define TILE_CELLS 16
#endif
#define MAX_PATH 2400

static f32 *g_nat;            /* natural terrain before roads */
static f32 *g_hd;             /* final heights (World heightfield) */
static f32 *g_rd;             /* distance to nearest road sample */
static f32 *g_rh;             /* road height at that sample */
static u8 *g_roof;            /* 1 = rock above a tunnel (collision ignores it) */
static u8 g_ugm[211 * 211]; /* space base ramp: 1 = ground over its tunnel (roof), 2 = the open cutting (not drawn) */
static u8 g_sandm[211 * 211]; /* 1 = sandy ground (round the bases, trodden footpaths) */
static Vec3 g_trail[1400];    /* footpaths through the countryside (island-local x, h, z); y < -999 = break */
static int g_ntrail;
static u8 g_tcut[ISL_N * ISL_N]; /* 1 = cut down inside a tunnel corridor (below the tunnel floor) */
static u8 g_tnear[ISL_N * ISL_N]; /* 1 = the nearest road sample is in a tunnel */
static u8 g_cavem[ISL_N * ISL_N]; /* round 68: the treasure cave's cells (1 = its rect, 2 = its corridor) */
static Vec3 g_isl_spawn, g_isl_spawn_fwd; /* the game starts at the entrance of the pirate town */
static int g_has_isl_spawn;
static struct { f32 x, z, h; int tunnel, board, pid; } g_path[MAX_PATH];
static int g_npath;
static int g_pfirst[16], g_pcount[16], g_npaths; /* sample range of each path */
static u32 t_sand, t_edge, t_rock, t_stone, t_cobble;

static f32 smooth01(f32 t) { t = CLAMP(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }

/* value noise: smooth, deterministic */
static f32 hash2(int x, int z) {
    u32 h = (u32)x * 374761393u + (u32)z * 668265263u + 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (f32)((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
static f32 vnoise(f32 x, f32 z) {
    int ix = (int)floorf(x), iz = (int)floorf(z);
    f32 tx = smooth01(x - ix), tz = smooth01(z - iz);
    f32 a = hash2(ix, iz), b = hash2(ix + 1, iz), c = hash2(ix, iz + 1), d = hash2(ix + 1, iz + 1);
    return (a + (b - a) * tx) * (1 - tz) + (c + (d - c) * tx) * tz;
}

/* LEGO raised-baseplate terraces: flat plateaus, steep but softened rock steps */
static f32 terrace(f32 v) {
    const f32 steps = 3.0f;
    f32 s = v * steps, k = floorf(s), f = s - k;
    return (k + smooth01((f - 0.72f) / 0.28f)) / steps;
}

/* the volcano (design space): centre, radius, crater */
#define VOL_X (-120.0f)
#define VOL_Z 250.0f
#define VOL_R 135.0f
static f32 natural_height(f32 lx, f32 lz) {
    f32 x = lx / KS, z = lz / KS; /* design space */
    /* island mask: land in the middle, sea towards the west/south/north edges,
     * east edge joins the highway at road level */
    f32 r = sqrtf(x * x * 0.8f + z * z) / 450.0f;
    f32 coast = 1.0f - smooth01((r - 0.62f) / 0.28f);
    f32 n = vnoise(x / 190.0f + 3.1f, z / 190.0f + 7.7f) * 0.75f + vnoise(x / 80.0f, z / 80.0f) * 0.25f;
    f32 land = 4.0f + terrace(n) * 13.0f; /* gentle rolling hills (LR raised baseplates) */
    /* the eastern approach from the highway is a low, open meadow - no walls to crash into */
    land = land + (2.5f - land) * smooth01((x - 200.0f) / 120.0f);
    /* the volcano: one big mountain, the ring road tunnels through it, lava in the crater */
    f32 dm = sqrtf((x - VOL_X) * (x - VOL_X) + (z - VOL_Z) * (z - VOL_Z)) / VOL_R;
    if (dm < 1.0f) {
        /* a cone, soft at the foot, cut off flat at the top (dm < 0.34): a broad rim to walk round the crater on */
        f32 f = 1.0f - MAX(dm, 0.34f);
        land += 165.0f * (0.55f * f + 0.45f * f * f) * smooth01(f * 4.0f);
        if (dm < 0.24f) land -= 24.0f * smooth01((0.24f - dm) / 0.06f); /* the crater: a steep wall down to a flat lava lake */
    }
    f32 h = -7.0f + (land + 7.0f) * smooth01(coast * 1.4f);
    { /* the knights' and the desert town's grounds: levelled just under their own (drawn) ground, blending out into the
       * island over 45 (design) - out into the sea too, so they are part of the coast */
        static const f32 I[2][3] = {{MINI_X, 0.0f, MINI_Y}, {DES_X, DES_Z, DES_Y}};
        const f32 R = MINI_R / KS, B = 45.0f;
        for (int k = 0; k < 2; k++) {
            f32 d = sqrtf((x - I[k][0]) * (x - I[k][0]) + (z - I[k][1]) * (z - I[k][1]));
            if (d < R + B) h = (I[k][2] - 0.25f) + (h - (I[k][2] - 0.25f)) * smooth01((d - R) / B);
        }
    }
    /* a narrow inlet from the south sea; the south road crosses it on a wooden bridge */
    f32 di = fabsf(x - 10.0f + (z + 300.0f) * 0.25f);
    if (z < -230.0f) h = h + (-6.0f - h) * smooth01(1.0f - (di - 14.0f) / 18.0f);
    return h;
}

#include "gen/roads.c"
#include "gen/buildings.c"
#include "gen/police.c"
#include "gen/crusher.c"
#include "gen/cemetery.c"
#include "gen/fitness.c"
#include "gen/bank.c"
#include "gen/kindergarten.c"
#include "gen/statue.c"
#include "gen/harbour.c"
#include "gen/iceplanet.c"
#include "gen/spacebase.c"
#include "gen/islets.c"
#include "gen/beach.c"
#include "gen/bridges.c"
#include "gen/dungeon.c"
#include "gen/mine.c"
/* the crater's rim: its heights kept (put 0), and put back (1) after the ground beside it has been levelled - whole out to 55 from
 * the middle, blending into the levelled ground by 63 */
static void crater_rim(f32 keep[480], int put) {
    int n = 0;
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N && n < 480; ix++) {
            f32 vx = -ISL_HALF + ix * ISL_CELL - VOL_X * KS, vz = -ISL_HALF + iz * ISL_CELL - VOL_Z * KS, d = sqrtf(vx * vx + vz * vz);
            if (d > 63.0f) continue;
            f32 *h = &g_hd[hf_index(ix, iz)];
            if (put) *h = keep[n] + (*h - keep[n]) * smooth01((d - 55.0f) / 8.0f);
            else keep[n] = *h;
            n++;
        }
}
static void sky_build(void);
#include "gen/parkhouse.c"
#include "gen/skyramp.c"
#include "gen/paintsign.c"
#include "gen/race.c"

static void island_generate(Vec3 c) {
    bpl_preload(); /* (no MeshBuilder may be open while one of them is built) */
    g_ic = c;
    int n = ISL_N * ISL_N;
    g_hd = (f32 *)arena_alloc(g_a, sizeof(f32) * n, 4);
    /* round 68: heap while the island is built (350 KB of Wii MEM1 BSS before), freed in world_generate */
    if (!g_rd) g_rd = (f32 *)calloc((size_t)n, sizeof(f32));
    if (!g_rh) g_rh = (f32 *)calloc((size_t)n, sizeof(f32));
    if (!g_nat) g_nat = (f32 *)malloc(sizeof(f32) * (size_t)n);
    if (!g_rd || !g_rh) return;
    g_roof = (u8 *)arena_alloc(g_a, (size_t)n, 1);
    if (!g_roof) return;
    memset(g_roof, 0, (size_t)n);
    if (!g_nat || !g_hd) return;
    t_sand = texcache_get("gamedata/racec2r1/pssand0.brt");
    t_edge = texcache_get("gamedata/racec0r1/graswall.brt");
    t_rock = texcache_get("gamedata/racec0r1/plnwal2.brt");
    t_stone = texcache_get("gamedata/racec2r0/ktbrick.brt");
    t_cobble = texcache_get("gamedata/racec2r0/ktcbstn.brt"); /* pavements */
    t_pflag = texcache_get("gamedata/racec2r1/pspirflg.brt");
    {
        MeshBuilder fm;
        mb_begin(&fm, g_a, 14.0f);
        pirate_flag(&fm, 0, 0, 0, 1.0f);
        g_pflag = mb_finish(&fm, "pirate flag");
    }
    for (int iz = 0; iz < ISL_N; iz++)
        for (int ix = 0; ix < ISL_N; ix++)
            g_nat[hf_index(ix, iz)] = natural_height(-ISL_HALF + ix * ISL_CELL, -ISL_HALF + iz * ISL_CELL);

    /* roads: a big loop round the island + a cross road over the plateau */
    static const f32 loop_wp[][2] = {
        {300, 12}, {180, 30}, {60, 150}, {-60, 230}, {-130, 255}, {-250, 200}, {-330, 90},
        {-350, -40}, {-300, -170}, {-170, -270}, {0, -300}, {150, -230}, {260, -120}, {325, -50},
    };
    /* the old road from the highway: now over a wooden bridge to the knights' little island in the east */
    /* the knights' town road (round 41): meets the ring road at right angles on its straight bit (312,-19) - a real T-junction.
     * Before it slid into the ring at its seam (300,12) at a shallow angle: the two roads overlapped for a long way and flickered */
    static const f32 entry_wp[][2] = {{MINI_X + 20, -47}, {MINI_X - 25, -40}, {352, -6}, {312, -19}};
    static const f32 cross_wp[][2] = {{180, 30}, {60, -40}, {-80, -60}, {-200, -60}, {-330, -40}};
    /* harbour town streets: main street north from the cross road, harbour street east-west */
    static const f32 town1_wp[][2] = {{-200, -60}, {-205, 20}, {-215, 100}, {-245, 185}};
    static const f32 town2_wp[][2] = {{-335, 60}, {-270, 62}, {-205, 60}, {-130, 55}};
    static const f32 des_wp[][2] = {{33, 171}, {44, 200}, {DES_X, DES_Z - 62}}; /* from the ring road north to the desert town (round 40:
                                                                                * off a flat bit of the ring, at a wider angle - where the ring climbs
                                                                                * the two roads' strips overlapped and the ground poked up) */
    static const f32 ug_wp[][2] = {{262, -118}, {228, -104}, {188, -110}, {UG_EX, UG_EZ}}; /* to the space base's ramp */
    g_npath = 0;
    g_npaths = 0;
    path_add(loop_wp, ARRAY_LEN(loop_wp), 1);
    int nloop = g_npath;
    path_add(cross_wp, ARRAY_LEN(cross_wp), 0);
    int ncross = g_npath - nloop;
    path_add(entry_wp, ARRAY_LEN(entry_wp), 0);
    int nentry = g_npath - nloop - ncross;
    int t1 = g_npath;
    path_add(town1_wp, ARRAY_LEN(town1_wp), 0);
    int nt1 = g_npath - t1, t2 = g_npath;
    path_add(town2_wp, ARRAY_LEN(town2_wp), 0);
    int nt2 = g_npath - t2, tu = g_npath;
    path_add(ug_wp, ARRAY_LEN(ug_wp), 0);
    int ntu = g_npath - tu, td = g_npath;
    path_add(des_wp, ARRAY_LEN(des_wp), 0);
    int ntd = g_npath - td;
    /* the paint shop's own little road (round 36): from the nearest point of the ring road to the garage at the player's
     * spot (PAINT_WX/WZ) - a T-junction at the ring, a dead end at the garage's forecourt */
    int tp = g_npath, ntp = 0;
    {
        f32 gx = PAINT_WX - c.x, gz = PAINT_WZ - c.z;
        int bs = 0;
        f32 bd = 1e30f;
        for (int s = 0; s < nloop; s++) {
            f32 dx = g_path[s].x - gx, dz = g_path[s].z - gz;
            if (dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, bs = s;
        }
        f32 dl = sqrtf(bd) + 1e-3f, ux = (gx - g_path[bs].x) / dl, uz = (gz - g_path[bs].z) / dl;
        f32 reach = dl - (PAINT_R + 8.0f); /* to the edge of its forecourt */
        if (reach > 12.0f) {
            static f32 pwp[3][2];
            pwp[0][0] = g_path[bs].x / KS, pwp[0][1] = g_path[bs].z / KS;
            pwp[1][0] = (g_path[bs].x + ux * reach * 0.5f) / KS, pwp[1][1] = (g_path[bs].z + uz * reach * 0.5f) / KS;
            pwp[2][0] = (g_path[bs].x + ux * reach) / KS, pwp[2][1] = (g_path[bs].z + uz * reach) / KS;
            path_add((const f32 (*)[2])pwp, 3, 0);
            ntp = g_npath - tp;
        }
    }
    g_ug_end = tu + ntu - 1; /* the ramp starts where this road ends */
    path_heights(0, nloop, 1);
    path_heights(nloop, ncross, 0);
    path_heights(nloop + ncross, nentry, 0);
    for (int k = 0; k < nentry; k++) { /* on the little island: a normal road at its ground level, not the bridge deck */
        __typeof__(g_path[0]) *p = &g_path[nloop + ncross + k];
        f32 dx = p->x - MINI_X * KS, dz = p->z;
        p->board = 0; /* (on land all the way now) */
        if (dx * dx + dz * dz < (MINI_R - 4.0f) * (MINI_R - 4.0f)) p->h = MINI_Y;
    }
    path_heights(t1, nt1, 0);
    path_heights(t2, nt2, 0);
    path_heights(tu, ntu, 0);
    path_heights(td, ntd, 0);
    if (ntp) path_heights(tp, ntp, 0);
    for (int k = 0; k < ntd; k++) { /* over the sea on a bridge; on the island at its ground level */
        __typeof__(g_path[0]) *p = &g_path[td + k];
        f32 dx = p->x - DES_X * KS, dz = p->z - DES_Z * KS;
        p->board = 0;
        if (dx * dx + dz * dz < (MINI_R - 4.0f) * (MINI_R - 4.0f)) p->h = DES_Y;
    }
    snap_ends(nloop, ncross);
    snap_ends(nloop + ncross, nentry);
    snap_ends(t1, nt1);
    snap_ends(t2, nt2);
    snap_ends(tu, ntu);
    snap_ends(td, ntd);
    if (ntp) { g_snap_start_only = 1; snap_ends(tp, ntp); g_snap_start_only = 0; }
    g_paint_road = ntp ? g_path[tp].pid : -1;
    for (int e = 0; e < 2; e++) { /* join the cross road smoothly onto the loop */
        int ci = e ? g_npath - 1 : nloop, best = 0;
        f32 bd = 1e9f;
        for (int s = 0; s < nloop; s++) {
            f32 dx = g_path[s].x - g_path[ci].x, dz = g_path[s].z - g_path[ci].z;
            if (dx * dx + dz * dz < bd) { bd = dx * dx + dz * dz; best = s; }
        }
        f32 target = g_path[best].h;
        for (int k = 0; k < 30 && k < ncross; k++) {
            int i = e ? g_npath - 1 - k : nloop + k;
            f32 t = smooth01(1.0f - k / 30.0f);
            g_path[i].h = g_path[i].h + (target - g_path[i].h) * t;
        }
    }
    { /* start: on the ring road in the east, where the old road from the highway came in */
        int i = 0, j = 2;
        g_isl_spawn = v3(c.x + g_path[i].x, g_path[i].h, c.z + g_path[i].z);
        g_isl_spawn_fwd = v3_norm(v3(g_path[j].x - g_path[i].x, 0, g_path[j].z - g_path[i].z));
        /* parked on the right-hand lane */
        g_isl_spawn = v3_add(g_isl_spawn, v3(-g_isl_spawn_fwd.z * 6.5f, 0, g_isl_spawn_fwd.x * 6.5f));
        g_has_isl_spawn = 1;
    }
    carve_roads();
    cave_carve();

    /* building sites, grouped like a real pirate island: a harbour town by the west
     * coast, the admiral's fortress on high ground, hideouts on the beaches */
    static Site sites[96];
    int ns = 0;
    static const struct { int kind; f32 hx; int count; f32 cx, cz, rad; } want[] = {
        {0, 66, 1, 40, -170, 170},    /* fortress (fence at 60, stone foundation 63) */
        {1, 30, 1, -280, 40, 140},    /* trading post near the harbour */
        {4, 22, 1, -240, 60, 90},     /* market square in the harbour town */
        {7, 24, 1, -170, -120, 140},  /* once the imperial guard house - since round 55f a plain house (the guard house is the fort's) */
        {10, 18, 3, -230, 60, 170},   /* shops (walk in, buy, rob) */
        {11, 28, 1, 60, 90, 140},     /* the islanders' camp */
        {22, 24, 1, 230, -40, 110},   /* the Octan petrol station (open country in the east: room to take off) */
        {2, 18, 24, -230, 60, 170},   /* town houses */
        {2, 18, 7, 150, 140, 90},     /* hamlet in the east */
        {2, 18, 6, -60, -230, 110},   /* a village in the south-west */
        {10, 18, 1, 150, 140, 90},    /* a shop in the hamlet */
        {13, 24, 1, -230, 60, 170},   /* the tavern in the harbour town */
        {13, 24, 1, 150, 140, 110},   /* ... and one in the hamlet */
        {16, 15, 2, -200, 20, 220},   /* blacksmiths */
        {14, 10, 1, 0, 0, 430},       /* the lighthouse on the shore */
        {17, 24, 1, 0, 0, 430},       /* a shipyard on the shore */
        {15, 12, 2, 0, 0, 400},       /* windmills on the hills */
        {18, 8, 4, 0, 0, 420},        /* wooden lookout towers */
        {19, 20, 1, -240, 40, 220},   /* fish market near the harbour */
        {20, 16, 1, -230, 60, 170},   /* the chapel in the harbour town */
        {20, 16, 1, -60, -230, 120},  /* ... and one in the south-west village */
        {21, 22, 1, -230, 60, 170},   /* a restaurant with a terrace in the harbour town */
        {21, 22, 1, 150, 140, 110},   /* ... and one in the hamlet */
        {3, 12, 8, 0, 0, 430},        /* plank shacks: beaches */
    };
    { /* the space base's ramp: nothing built over the open cut (the cavern itself is deep under the ground) */
        f32 ex = UG_EX * KS, ez = UG_EZ * KS, dx = UG_CX * KS - ex, dz = UG_CZ * KS - ez, dl = sqrtf(dx * dx + dz * dz);
        for (int k = 0; k < 3; k++)
            sites[ns++] = (Site){ex + dx / dl * (20.0f + k * 30.0f), ez + dz / dl * (20.0f + k * 30.0f), 20, 20, 23};
    }
    { /* the pirates' base: just one, west of the harbour town, a little way off the road
       * (the LR hideout on stilts is ~110 x 66 at this scale: its front ~9 from the road's edge) */
        f32 x = -1394.0f - c.x, z = -53.0f - c.z;
        const f32 want_d = ROAD_HW + 74.0f; /* the palisade ~12 off the road, room for a cannon in front of the hideout */
        for (int it = 0; it < 80; it++) {
            f32 d = road_dist(x, z);
            if (fabsf(d - want_d) < 1.0f) break;
            f32 gx = road_dist(x + 2, z) - road_dist(x - 2, z), gz = road_dist(x, z + 2) - road_dist(x, z - 2);
            f32 gl = sqrtf(gx * gx + gz * gz) + 1e-4f, step = CLAMP(want_d - d, -3.0f, 3.0f);
            x += gx / gl * step;
            z += gz / gl * step;
        }
        flatten(x, z, 66, 66, isl_h(x, z));
        g_w->pirate_home = v3(c.x + x, isl_h(x, z), c.z + z);
        ug_cut(); /* the open part of the space base ramp: a cutting in the ground */
        { /* the spot for the cannon (the player picked it): a little round hill */
            f32 hx = -1383.0f - c.x, hz = -7.0f - c.z, top = isl_h(hx, hz) + 2.6f;
            for (int iz = 0; iz < ISL_N; iz++)
                for (int ix = 0; ix < ISL_N; ix++) {
                    f32 vx = -ISL_HALF + ix * ISL_CELL - hx, vz = -ISL_HALF + iz * ISL_CELL - hz, d = sqrtf(vx * vx + vz * vz);
                    int k = hf_index(ix, iz);
                    if (d > 16.0f || g_rd[k] < ROAD_HW + ISL_CELL * 1.2f + 1.0f) continue;
                    f32 t = d < 6.0f ? 1.0f : 1.0f - smooth01((d - 6.0f) / 10.0f);
                    g_hd[k] = MAX(g_hd[k], g_hd[k] + (top - g_hd[k]) * t);
                }
            g_cannon_spot = v3(hx, 0, hz);
            { /* Redbeard starts here: on the road in front of the pirates' base (parked on the right-hand lane) */
                int best = 0;
                f32 bd = 1e18f;
                for (int s = 0; s < g_npath; s++) {
                    f32 dx = g_path[s].x - hx, dz = g_path[s].z - hz;
                    if (!g_path[s].tunnel && !g_path[s].board && dx * dx + dz * dz < bd) { bd = dx * dx + dz * dz; best = s; }
                }
                int j = best + 2 < g_npath && g_path[best + 2].pid == g_path[best].pid ? best + 2 : best - 2;
                Vec3 f = v3_norm(v3(g_path[j].x - g_path[best].x, 0, g_path[j].z - g_path[best].z));
                if (j < best) f = v3_scale(f, -1.0f);
                g_isl_spawn = v3(c.x + g_path[best].x - f.z * 6.5f, g_path[best].h, c.z + g_path[best].z + f.x * 6.5f);
                g_isl_spawn_fwd = f;
                g_has_isl_spawn = 1;
            }
        }
        sites[ns++] = (Site){x, z, 44, 44, 9};
    }
    { /* the paint shop: its own road in front (round 36) */
        f32 x = PAINT_WX - c.x, z = PAINT_WZ - c.z;
        flatten(x, z, PAINT_R, PAINT_R, isl_h(x, z));
        sites[ns++] = (Site){x, z, PAINT_R, PAINT_R, 24};
    }
    int sweep = 0; /* street sweep for town houses (per generation: same town every time) */
    for (int wv = 0; wv < ARRAY_LEN(want); wv++)
        for (int k = 0; k < want[wv].count; k++)
            for (int tries = 0; tries < 600; tries++) {
                f32 a = frnd(0, 6.2831853f), rr = sqrtf(frnd(0, 1)) * want[wv].rad * KS;
                f32 wcx = want[wv].cx * KS, wcz = want[wv].cz * KS, wrad = want[wv].rad * KS;
                f32 x = wcx + cosf(a) * rr, z = wcz + sinf(a) * rr;
                if (want[wv].kind == 2 || want[wv].kind == 10) { /* town houses line the streets, front to the road */
                    /* sweep along every road (both sides) instead of random picks: fills the streets */
                    int sw = sweep++;
                    int sp = (sw / 2 * 3) % g_npath, sn = MIN(sp + 1, g_npath - 1), sv = MAX(sp - 1, 0);
                    if (g_path[sp].tunnel || g_path[sp].board) continue;
                    f32 dx = g_path[sn].x - g_path[sv].x, dz = g_path[sn].z - g_path[sv].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
                    f32 side = (sw & 1) ? 1.0f : -1.0f, off = ROAD_HW + want[wv].hx + 6.0f;
                    x = g_path[sp].x - dz / dl * side * off;
                    z = g_path[sp].z + dx / dl * side * off;
                    if ((x - wcx) * (x - wcx) + (z - wcz) * (z - wcz) > wrad * wrad)
                        continue;
                }
                if (fabsf(x) > ISL_HALF - 50 || fabsf(z) > ISL_HALF - 50 || x > ISL_HALF - 120) continue;
                if ((x / KS - VOL_X) * (x / KS - VOL_X) + (z / KS - VOL_Z) * (z / KS - VOL_Z) < 130.0f * 130.0f)
                    continue; /* the volcano */
                if (in_park(x, z, want[wv].hx + 10.0f)) continue; /* (the car park, the knights' and the desert town) */
                f32 r = want[wv].hx, h0 = isl_h(x, z);
                int hide = want[wv].kind == 3 || want[wv].kind == 9 || want[wv].kind == 14 || want[wv].kind == 17; /* on the shore */
                if (hide ? (h0 < 0.8f || h0 > 6.0f) : h0 < 5.0f) continue; /* hideouts at the shore */
                if (want[wv].kind == 15 && h0 < 11.0f) continue; /* windmills up on the hills */
                f32 rdist = road_dist(x, z);
                int townhouse = want[wv].kind == 2 || want[wv].kind == 10;
                if (rdist < ROAD_HW + r + (townhouse ? 4.0f : want[wv].kind == 0 ? 2.0f : 8.0f)) continue;
                if (townhouse && rdist > ROAD_HW + r + 40) continue; /* houses line the roads */
                g_site_gap = townhouse ? 3.0f : 8.0f; /* terraced town houses stand close */
                int free_ = site_free(sites, ns, x, z, r);
                g_site_gap = 8.0f;
                if (!free_) continue;
                f32 mn = 1e9f, mx = -1e9f;
                for (int s = 0; s < 9; s++) {
                    f32 hh = isl_h(x + ((s % 3) - 1) * r, z + ((s / 3) - 1) * r);
                    mn = MIN(mn, hh);
                    mx = MAX(mx, hh);
                }
                if (mx - mn > (hide ? 8.0f : want[wv].kind == 0 ? 18.0f : townhouse ? 14.0f : want[wv].kind == 15 ? 11.0f : 7.0f)) continue;
                f32 base = hide ? MAX(mx, 1.5f) : (mn + mx) * 0.5f;
                if (!hide) flatten(x, z, r + (want[wv].kind == 0 ? 16.0f : 0.0f), r + (want[wv].kind == 0 ? 16.0f : 0.0f), base);
                sites[ns++] = (Site){x, z, r, r, want[wv].kind};
                break;
            }
    if (plat_getenv("BRW_PATHDBG")) { /* test hook BRW_PATHDBG=x,z: road samples near a world point */
        float qx = 0, qz = 0;
        sscanf(plat_getenv("BRW_PATHDBG"), "%f,%f", &qx, &qz);
        for (int i = 0; i < g_npath; i++)
            if (fabsf(c.x + g_path[i].x - qx) < 40 && fabsf(c.z + g_path[i].z - qz) < 40)
                LOG("path %d pid %d (%.0f %.0f) h %.1f nat %.1f tunnel %d", i, g_path[i].pid, c.x + g_path[i].x, c.z + g_path[i].z,
                    g_path[i].h, natural_height(g_path[i].x, g_path[i].z), g_path[i].tunnel);
    }
    { /* round 60: the town house at ~(-1919, -128) becomes a jump ramp for the car (buildings.c jump_ramp) */
        int best = -1;
        f32 bd = 12.0f * 12.0f;
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1919.0f, dz = c.z + sites[i].z + 128.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            { /* 18-12: its foot lay on the pavement (walkers could not get by) - back onto the grass */
                f32 sx = sites[best].x, sz = sites[best].z, gx = road_dist(sx + 1, sz) - road_dist(sx - 1, sz), gz = road_dist(sx, sz + 1) - road_dist(sx, sz - 1), gl = sqrtf(gx * gx + gz * gz) + 1e-4f;
                sites[best].x += gx / gl * 13.0f, sites[best].z += gz / gl * 13.0f;
            }
            g_ramp_lx = sites[best].x, g_ramp_lz = sites[best].z;
            { /* 19-12 (3: grass up through the ramp near its foot, a high edge after it): the plot was levelled as a
               * house's - a mound 1.3 over the pavement at the foot. Now level with the ground by the road (before the terrain mesh) */
                f32 sx = sites[best].x, sz = sites[best].z, gx = road_dist(sx + 1, sz) - road_dist(sx - 1, sz), gz = road_dist(sx, sz + 1) - road_dist(sx, sz - 1), gl = sqrtf(gx * gx + gz * gz) + 1e-4f;
                f32 lv = 1e9f, h0 = isl_h(sx, sz);
                for (f32 d = 18.0f; d <= 32.0f; d += 2.0f) lv = MIN(lv, isl_h(sx - gx / gl * d, sz - gz / gl * d));
                lv += 0.2f;
                if (lv < h0 - 0.2f) flatten(sx, sz, 26.0f, 26.0f, lv); /* (the old plot lay 13 nearer the road: all of it) */
                if (plat_getenv("BRW_SITES")) LOG("jump ramp plot: %.1f -> %.1f", h0, lv < h0 - 0.2f ? lv : h0);
            }
            g_rclear_x[0] = c.x + sites[best].x, g_rclear_z[0] = c.z + sites[best].z, g_rclear_r[0] = 27.0f;
        }
        best = -1, bd = 12.0f * 12.0f; /* round 62: the town house at ~(-1466, 181) becomes the barracks (buildings.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1466.0f, dz = c.z + sites[i].z - 181.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_barr_lx = sites[best].x, g_barr_lz = sites[best].z;
            g_rclear_x[1] = c.x + sites[best].x, g_rclear_z[1] = c.z + sites[best].z, g_rclear_r[1] = 25.0f;
        }
        best = -1, bd = 12.0f * 12.0f; /* round 65: the town house at ~(-1808, -56) becomes the clothes shop (buildings.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1808.0f, dz = c.z + sites[i].z + 50.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_tail_lx = sites[best].x, g_tail_lz = sites[best].z;
            g_rclear_x[2] = c.x + sites[best].x, g_rclear_z[2] = c.z + sites[best].z, g_rclear_r[2] = 22.0f; /* (no barrels or palms in front of its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* round 69: the town house at ~(-1515, 103) goes - the witch's tree stands there */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1515.0f, dz = c.z + sites[i].z - 108.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_witch_lx = sites[best].x, g_witch_lz = sites[best].z;
            g_rclear_x[3] = c.x + sites[best].x, g_rclear_z[3] = c.z + sites[best].z, g_rclear_r[3] = 30.0f; /* (its fence, lamps, palms) */
        }
        best = -1, bd = 20.0f * 20.0f; /* round 70: the town house at ~(-1972, 124) becomes the Octan workshop (buildings.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1972.0f, dz = c.z + sites[i].z - 124.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_gar_lx = sites[best].x, g_gar_lz = sites[best].z;
            g_rclear_x[5] = c.x + sites[best].x, g_rclear_z[5] = c.z + sites[best].z, g_rclear_r[5] = 44.0f; /* (barrels, lamp posts, palms round it) */
        }
        best = -1, bd = 20.0f * 20.0f; /* round 72: the town house at ~(-1957, 8) becomes the party house (buildings.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1957.0f, dz = c.z + sites[i].z - 8.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            sites[best].z += 24.0f; /* 18-12 v3: back from the corner - the sky ramp goes between it and the billboard */
            g_party_lx = sites[best].x, g_party_lz = sites[best].z;
            g_rclear_x[6] = c.x + sites[best].x, g_rclear_z[6] = c.z + sites[best].z, g_rclear_r[6] = 26.0f; /* (palms, barrels, lamps by its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* round 73: the town house at ~(-2176, -15) is the clockmaker's (slow time) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2176.0f, dz = c.z + sites[i].z + 15.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_clock_lx = sites[best].x, g_clock_lz = sites[best].z;
            g_rclear_x[7] = c.x + sites[best].x, g_rclear_z[7] = c.z + sites[best].z, g_rclear_r[7] = 22.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* the town house at ~(-2105, 214) is the wind shop (the tornado power-up) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2105.0f, dz = c.z + sites[i].z - 214.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_wind_lx = sites[best].x, g_wind_lz = sites[best].z;
            g_rclear_x[24] = c.x + sites[best].x, g_rclear_z[24] = c.z + sites[best].z, g_rclear_r[24] = 22.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* the town house at ~(-1764, -41) is the jetpack shop */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1764.0f, dz = c.z + sites[i].z + 41.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_jet_lx = sites[best].x, g_jet_lz = sites[best].z;
            g_rclear_x[28] = c.x + sites[best].x, g_rclear_z[28] = c.z + sites[best].z, g_rclear_r[28] = 22.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* the town house at ~(-1538, 258) is the paint shop where one draws the pattern oneself */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1538.0f, dz = c.z + sites[i].z - 258.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_art_lx = sites[best].x, g_art_lz = sites[best].z;
            g_rclear_x[26] = c.x + sites[best].x, g_rclear_z[26] = c.z + sites[best].z, g_rclear_r[26] = 27.0f; /* (the lamp post in front of it, palms, barrels) */
        }
        best = -1, bd = 20.0f * 20.0f; /* the town house at ~(-2075, -110) is the taco stand */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2075.0f, dz = c.z + sites[i].z + 110.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_taco_lx = sites[best].x, g_taco_lz = sites[best].z;
            g_rclear_x[25] = c.x + sites[best].x, g_rclear_z[25] = c.z + sites[best].z, g_rclear_r[25] = 22.0f;
        }
        best = -1, bd = 20.0f * 20.0f; /* the town house at ~(-1424, 132) is the ROTTEN FISH stand */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1424.0f, dz = c.z + sites[i].z - 132.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_fish_lx = sites[best].x, g_fish_lz = sites[best].z;
            g_rclear_x[27] = c.x + sites[best].x, g_rclear_z[27] = c.z + sites[best].z, g_rclear_r[27] = 22.0f;
        }
        best = -1, bd = 20.0f * 20.0f; /* 16-12: the town house at ~(-1773, -456) is Radio Bricks' studio */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1773.0f, dz = c.z + sites[i].z + 456.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_radio_lx = sites[best].x, g_radio_lz = sites[best].z;
            g_rclear_x[8] = c.x + sites[best].x, g_rclear_z[8] = c.z + sites[best].z, g_rclear_r[8] = 22.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* 16-12: the town house at ~(-2001, -118) is the gun shop */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2001.0f, dz = c.z + sites[i].z + 118.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_gshop_lx = sites[best].x, g_gshop_lz = sites[best].z;
            g_rclear_x[9] = c.x + sites[best].x, g_rclear_z[9] = c.z + sites[best].z, g_rclear_r[9] = 27.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 30.0f * 30.0f; /* 20-12: the old shop at ~(-2066, 258) is a second gun shop (the supermarket kind) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2066.0f, dz = c.z + sites[i].z - 258.0f;
            if (sites[i].kind == 10 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_gshop2_lx = sites[best].x, g_gshop2_lz = sites[best].z;
            g_rclear_x[12] = c.x + sites[best].x, g_rclear_z[12] = c.z + sites[best].z, g_rclear_r[12] = 27.0f; /* (no barrels or palms at its door) */
            if (plat_getenv("BRW_SITES")) LOG("gun shop 2 site at %.0f %.0f", c.x + sites[best].x, c.z + sites[best].z);
        }
        best = -1, bd = 30.0f * 30.0f; /* 22-12: the town house at ~(-1378, 88) is a third gun shop (the supermarket kind) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1378.0f, dz = c.z + sites[i].z - 88.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd && !(sites[i].x == g_gshop_lx && sites[i].z == g_gshop_lz)) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_gshop3_lx = sites[best].x, g_gshop3_lz = sites[best].z;
            if (plat_getenv("BRW_SITES")) LOG("gun shop 3 site at %.0f %.0f", c.x + sites[best].x, c.z + sites[best].z);
        }
        best = -1, bd = 30.0f * 30.0f; /* 20-12: the old shop at ~(-2006, 197) is the power-up shop */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2006.0f, dz = c.z + sites[i].z - 197.0f;
            if (sites[i].kind == 10 && dx * dx + dz * dz < bd && !(sites[i].x == g_gshop2_lx && sites[i].z == g_gshop2_lz)) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_pushop_lx = sites[best].x, g_pushop_lz = sites[best].z;
            g_rclear_x[18] = c.x + sites[best].x, g_rclear_z[18] = c.z + sites[best].z, g_rclear_r[18] = 27.0f;
            if (plat_getenv("BRW_SITES")) LOG("power-up shop site at %.0f %.0f", c.x + sites[best].x, c.z + sites[best].z);
        }
        best = -1, bd = 24.0f * 24.0f; /* 21-12: the hideout at ~(-1312, -316) is the car crusher (gen/crusher.c) - the sand
                                       * round it wider and a sandy track to it from the road (after sand_and_trails) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1312.0f, dz = c.z + sites[i].z + 316.0f;
            if (sites[i].kind == 3 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_crush_lx = sites[best].x, g_crush_lz = sites[best].z;
            g_rclear_x[22] = c.x + sites[best].x, g_rclear_z[22] = c.z + sites[best].z, g_rclear_r[22] = 30.0f; /* (palms, barrels, bushes) */
        }
        best = -1, bd = 20.0f * 20.0f; /* 16-12: the town house at ~(-2132, 167) is MC PIRAT, the burger bar */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2132.0f, dz = c.z + sites[i].z - 167.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_burger_lx = sites[best].x, g_burger_lz = sites[best].z;
            g_rclear_x[10] = c.x + sites[best].x, g_rclear_z[10] = c.z + sites[best].z, g_rclear_r[10] = 22.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* 16-12: the town house on the corner at ~(-1974, -33) is the billboard */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1974.0f, dz = c.z + sites[i].z + 33.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_bill_lx = sites[best].x, g_bill_lz = sites[best].z;
            g_rclear_x[11] = c.x + sites[best].x, g_rclear_z[11] = c.z + sites[best].z, g_rclear_r[11] = 20.0f;
        }
        best = -1, bd = 20.0f * 20.0f; /* 16-12: the town house at ~(-2173, 26) by the harbour is the number plate shop */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2173.0f, dz = c.z + sites[i].z - 26.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_plate_lx = sites[best].x, g_plate_lz = sites[best].z;
            g_rclear_x[13] = c.x + sites[best].x, g_rclear_z[13] = c.z + sites[best].z, g_rclear_r[13] = 27.0f; /* (the lamp post in front of it, palms, barrels) */
        }
        best = -1, bd = 20.0f * 20.0f; /* 16-12: the town house at ~(-1959, -124) is the public toilet (toilet.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1959.0f, dz = c.z + sites[i].z + 124.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_wc_lx = sites[best].x, g_wc_lz = sites[best].z;
            g_rclear_x[14] = c.x + sites[best].x, g_rclear_z[14] = c.z + sites[best].z, g_rclear_r[14] = 22.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 20.0f * 20.0f; /* the town house at ~(-1733, -463), to the right of Radio Bricks: a toilet like the town's */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1733.0f, dz = c.z + sites[i].z + 463.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_wc2_lx = sites[best].x, g_wc2_lz = sites[best].z;
            g_rclear_x[23] = c.x + sites[best].x, g_rclear_z[23] = c.z + sites[best].z, g_rclear_r[23] = 22.0f;
        }
        best = -1, bd = 20.0f * 20.0f; /* 18-12: the town house at ~(-1869, -131) is the police station (gen/police.c) - set
                                       * 14 further back from the road (room for a forecourt), the ground round it levelled */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1869.0f, dz = c.z + sites[i].z + 131.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            f32 sx = sites[best].x, sz = sites[best].z, gx = road_dist(sx + 1, sz) - road_dist(sx - 1, sz), gz = road_dist(sx, sz + 1) - road_dist(sx, sz - 1), gl = sqrtf(gx * gx + gz * gz) + 1e-4f;
            sites[best].x += gx / gl * 14.0f, sites[best].z += gz / gl * 14.0f;
            g_pol_lx = sites[best].x, g_pol_lz = sites[best].z;
            sites[best].hx = sites[best].hz = 32.0f; /* (flags, lamps and the like keep off the forecourt) */
            flatten(g_pol_lx, g_pol_lz, 30.0f, 30.0f, isl_h(g_pol_lx, g_pol_lz));
            g_rclear_x[15] = c.x + sites[best].x, g_rclear_z[15] = c.z + sites[best].z, g_rclear_r[15] = 42.0f; /* (the palms, lamps, barrels round it) */
        }
        best = -1, bd = 20.0f * 20.0f; /* 18-12: the town house at ~(-2042, 147) is PIRATFITNESS (gen/fitness.c, gym.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2042.0f, dz = c.z + sites[i].z - 147.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_gym_lx = sites[best].x, g_gym_lz = sites[best].z;
            g_rclear_x[16] = c.x + sites[best].x, g_rclear_z[16] = c.z + sites[best].z, g_rclear_r[16] = 30.0f; /* (no barrels or palms at its door) */
        }
        best = -1, bd = 26.0f * 26.0f; /* 19-12: the town house at ~(-1855, -56) is RØDSKÆG BANK (gen/bank.c, bank.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1855.0f, dz = c.z + sites[i].z + 50.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_bank_lx = sites[best].x, g_bank_lz = sites[best].z;
            g_rclear_x[17] = c.x + sites[best].x, g_rclear_z[17] = c.z + sites[best].z, g_rclear_r[17] = 32.0f; /* (the props round it) */
            if (plat_getenv("BRW_SITES")) LOG("bank site at %.0f %.0f", c.x + sites[best].x, c.z + sites[best].z);
        }
        best = -1, bd = 26.0f * 26.0f; /* 19-12: the town house at ~(-1920, 185) is RØDSKÆG BØRNEHAVE (gen/kindergarten.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 1920.0f, dz = c.z + sites[i].z - 185.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_kg_lx = sites[best].x, g_kg_lz = sites[best].z;
            g_rclear_x[19] = c.x + sites[best].x, g_rclear_z[19] = c.z + sites[best].z, g_rclear_r[19] = 30.0f; /* (the props round it) */
            if (plat_getenv("BRW_SITES")) LOG("kindergarten site at %.0f %.0f", c.x + sites[best].x, c.z + sites[best].z);
        }
        best = -1, bd = 26.0f * 26.0f; /* 20-12: the town house at ~(-2010, 43) is the gold statue's plinth (gen/statue.c) */
        for (int i = 0; i < ns; i++) {
            f32 dx = c.x + sites[i].x + 2010.0f, dz = c.z + sites[i].z - 43.0f;
            if (sites[i].kind == 2 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
        }
        if (best >= 0) {
            g_statue_lx = sites[best].x, g_statue_lz = sites[best].z;
            g_rclear_x[21] = c.x + sites[best].x, g_rclear_z[21] = c.z + sites[best].z, g_rclear_r[21] = 30.0f; /* (the palms round it) */
            if (plat_getenv("BRW_SITES")) LOG("statue site at %.0f %.0f", c.x + sites[best].x, c.z + sites[best].z);
        }
        bridge_plan(sites, ns, c); /* round 69: the rope bridges' anchors (and the town house that becomes a tall tower) */
    }
    if (plat_getenv("BRW_SITES")) /* test hook: list building sites in world coordinates */
        for (int i = 0; i < ns; i++)
            LOG("site kind %d at %.0f %.1f %.0f (r %.0f)", sites[i].kind, c.x + sites[i].x, isl_h(sites[i].x, sites[i].z), c.z + sites[i].z, sites[i].hx);
    { /* Sabre Island: a sandy islet off the coast, joined to the beach by a sandbar */
        static const f32 ang[] = {-2.2f, -1.9f, -2.5f, 2.3f, 1.2f, -1.2f};
        for (int ai = 0; ai < 6 && ns < 96; ai++) {
            f32 dx = cosf(ang[ai]), dz = sinf(ang[ai]), coast = -1;
            for (f32 t = 150; t < ISL_HALF - 40; t += 4)
                if (isl_h(dx * t, dz * t) < -1.0f) { coast = t; break; }
            if (coast < 0 || coast + 75 > ISL_HALF - 15) continue;
            f32 ix = dx * (coast + 55), iz = dz * (coast + 55);
            if (!site_free(sites, ns, ix, iz, 30) || road_dist(dx * (coast - 20), dz * (coast - 20)) < ROAD_HW + 4) continue;
            for (int k = 0; k < ISL_N * ISL_N; k++) {
                f32 vx = -ISL_HALF + (k % ISL_N) * ISL_CELL, vz = -ISL_HALF + (k / ISL_N) * ISL_CELL;
                f32 d = sqrtf((vx - ix) * (vx - ix) + (vz - iz) * (vz - iz));
                f32 islet = d < 26 ? 2.2f : d < 40 ? 2.2f - (d - 26) / 14 * 9.0f : -99.0f; /* sand: below 2.5 */
                /* the sandbar: distance to the segment coast-10 .. islet */
                f32 ax = dx * (coast - 10), az = dz * (coast - 10), sx = ix - ax, sz = iz - az, sl = sx * sx + sz * sz;
                f32 tt = CLAMP(((vx - ax) * sx + (vz - az) * sz) / sl, 0.0f, 1.0f);
                f32 bx = ax + sx * tt - vx, bz = az + sz * tt - vz, bd = sqrtf(bx * bx + bz * bz);
                f32 bar = bd < 6 ? 1.0f : bd < 14 ? 1.0f - (bd - 6) / 8 * 6.0f : -99.0f;
                f32 want = MAX(islet, bar);
                if (want > g_hd[k]) g_hd[k] = want;
            }
            { /* a wide, flat gap through the bank between the road and the beach: the tower can be seen (and reached) from
               * the road - the ground falls gently from the road's height down to the sandbar */
                int rs = 0;
                f32 rb = 1e30f, px = dx * (coast - 40), pz = dz * (coast - 40);
                for (int s2 = 0; s2 < g_npath; s2++) {
                    f32 ex = g_path[s2].x - px, ez = g_path[s2].z - pz;
                    if (ex * ex + ez * ez < rb) { rb = ex * ex + ez * ez; rs = s2; }
                }
                f32 rh = g_path[rs].h + 0.3f, bx0 = g_path[rs].x, bz0 = g_path[rs].z, ax = dx * (coast - 4), az = dz * (coast - 4);
                f32 sx = ax - bx0, sz = az - bz0, sl = sx * sx + sz * sz + 1e-3f;
                for (int k = 0; k < ISL_N * ISL_N; k++) {
                    f32 vx = -ISL_HALF + (k % ISL_N) * ISL_CELL, vz = -ISL_HALF + (k / ISL_N) * ISL_CELL;
                    f32 tt = CLAMP(((vx - bx0) * sx + (vz - bz0) * sz) / sl, 0.0f, 1.0f);
                    f32 qx = bx0 + sx * tt - vx, qz = bz0 + sz * tt - vz, qd = sqrtf(qx * qx + qz * qz);
                    if (qd > 40.0f || g_roof[k]) continue;
                    f32 target = rh + (1.6f - rh) * tt, keep = smooth01((qd - 28.0f) / 12.0f); /* (soft sides) */
                    f32 cut = target + (g_hd[k] - target) * keep;
                    if (cut < g_hd[k]) g_hd[k] = cut;
                }
                if (plat_getenv("BRW_SITES")) LOG("sabre gap from road %.0f %.0f (h %.1f)", c.x + bx0, c.z + bz0, rh);
            }
            sites[ns++] = (Site){ix, iz, 26, 26, 12};
            if (g_npalms) place_model(g_palms[0], 0.7f, g_ic, ix - dz * 17, iz + dx * 17, 2.2f, 1.0f, 1.0f, 1);
            if (plat_getenv("BRW_SITES")) LOG("sabre island at %.0f %.0f", c.x + ix, c.z + iz);
            break;
        }
    }
    { /* a plateau on the volcano's flank (facing the town) - round 74: DJ Redbeard's club (gen/buildings.c dj_club,
       * site kind 25) instead of the pirate shack: a big hall on the flat, a deck on stilts out over the slope */
        f32 dx = -110.0f, dz = -190.0f, dl = sqrtf(dx * dx + dz * dz);
        f32 px = (VOL_X + dx / dl * VOL_R * 0.42f) * KS, pz = (VOL_Z + dz / dl * VOL_R * 0.42f) * KS;
        f32 level = isl_h(px, pz) - 2.0f;
        if (level > 20.0f && ns < 95) {
            f32 rim[480];
            crater_rim(rim, 0);
            flatten(px, pz, 24, 24, level);
            { /* the hall's footprint flat too (in the club's frame: z = out from the volcano, down the slope) */
                f32 ox = px - VOL_X * KS, oz = pz - VOL_Z * KS, ol = sqrtf(ox * ox + oz * oz) + 1e-3f;
                g_dj_fx = ox / ol, g_dj_fz = oz / ol;
                g_dj_lx = px, g_dj_lz = pz;
                flatten_dir(px, pz, g_dj_fx, g_dj_fz, DJ_HX + 2.0f, -DJ_Z0 + 2.0f, DJ_Z1 + 1.0f, level, 8.0f);
            }
            crater_rim(rim, 1);
            for (int iz = 0; iz < ISL_N; iz++) /* the mountain keeps its own shape behind the hall and up beside it (dj_bank fills in
                                                * right behind the wall), and never stands inside it (the rock over the road tunnel) */
                for (int ix = 0; ix < ISL_N; ix++) {
                    int k = hf_index(ix, iz);
                    f32 vx = -ISL_HALF + ix * ISL_CELL - px, vz = -ISL_HALF + iz * ISL_CELL - pz;
                    f32 lz = vx * g_dj_fx + vz * g_dj_fz, ax = fabsf(vx * g_dj_fz - vz * g_dj_fx);
                    if (ax > 46.0f || lz < -48.0f || lz > DJ_Z1 + 1.0f || g_tcut[k] == 1) continue;
                    if (ax < DJ_HX + (lz < 0.0f ? 8.6f : 1.5f) && lz > DJ_Z0 - 8.6f) { /* (every corner of a cell that reaches into it) */
                        if (level > g_rh[k] + TUN_H + 3.0f) g_hd[k] = level;
                        else if (plat_getenv("BRW_SITES")) LOG("DJ club: rock over the tunnel at %.0f %.0f (road %.1f, floor %.1f)", ax, lz, g_rh[k], level);
                    } else if (lz < 2.0f && !g_roof[k])
                        g_hd[k] += (natural_height(vx + px, vz + pz) - g_hd[k]) * smooth01((2.0f - lz) / 5.0f);
                }
            sites[ns++] = (Site){px, pz, 14, 14, 25};
            if (plat_getenv("BRW_SITES")) LOG("volcano plateau at %.0f %.1f %.0f (DJ club, out %.2f %.2f)", c.x + px, level, c.z + pz, g_dj_fx, g_dj_fz);
        }
    }
    sky_plan(); /* 18-12: the sky ramp off the car park house (gen/skyramp.c): its line, and the cutting at its foot */
    cem_grade(); /* (gen/cemetery.c) */
    /* rebuild the heightfield into the world after flattening */
    HeightField *hf = &g_w->hf[0];
    hf->x0 = c.x - ISL_HALF;
    hf->z0 = c.z - ISL_HALF;
    hf->cell = ISL_CELL;
    hf->nx = hf->nz = ISL_N;
    hf->h = g_hd;
    hf->roof = g_roof;
    g_w->sea_level = 0.0f;

    sand_and_trails(sites, ns);
    if (g_crush_lx < 1e8f) { /* 21-12: the car crusher's yard - a wide sandy patch, and a sandy track to it from the nearest road */
        for (int a = 0; a < 48; a++) {
            f32 an = a * 6.2831853f / 48, rr = 30.0f * (0.9f + 0.1f * sinf(an * 3.0f));
            for (f32 t = 0; t < 1.0f; t += 0.15f) sand_mark(g_crush_lx + cosf(an) * rr * t, g_crush_lz + sinf(an) * rr * t, 7.0f);
        }
        f32 x = g_crush_lx, z = g_crush_lz;
        for (int st = 0; st < 40 && road_dist(x, z) > ROAD_HW; st++) { /* (downhill on the road distance: to the road) */
            f32 gx = road_dist(x + 1, z) - road_dist(x - 1, z), gz = road_dist(x, z + 1) - road_dist(x, z - 1), gl = sqrtf(gx * gx + gz * gz) + 1e-4f;
            x -= gx / gl * 3.0f, z -= gz / gl * 3.0f;
            sand_mark(x, z, 6.0f);
        }
    }
    bch_shape(sites, ns); /* the beaches (gen/beach.c) */
    g_w->gmat = (u8 *)arena_alloc(g_a, (size_t)ISL_N * ISL_N, 1); /* 16-12: what the ground is (footstep sounds) */
    if (g_w->gmat)
        for (int i = 0; i < ISL_N * ISL_N; i++) g_w->gmat[i] = (u8)((g_rd[i] < ROAD_HW + 1.0f ? 1 : 0) | (g_sandm[i] ? 2 : 0));
    if (plat_getenv("BRW_MAPDUMP")) { /* test: heights, road distance, sand, sites as raw data (tools/dev/islandmap.py) */
        FILE *f = fopen(plat_getenv("BRW_MAPDUMP"), "wb");
        if (f) {
            fwrite(g_hd, 4, ISL_N * ISL_N, f), fwrite(g_rd, 4, ISL_N * ISL_N, f), fwrite(g_sandm, 1, ISL_N * ISL_N, f);
            for (int i = 0; i < ns; i++) { f32 q[5] = {sites[i].x, sites[i].z, sites[i].hx, sites[i].hz, (f32)sites[i].kind}; fwrite(q, 4, 5, f); }
            fclose(f);
        }
    }
    bake_sun(sites, ns);
    /* terrain tiles with LOD */
    int tiles = (ISL_N - 1 + TILE_CELLS - 1) / TILE_CELLS;
    /* round 68: tiles with tunnel rock / the cave / the space base cutting - and their neighbours (cracks along the shared edge) -
     * get no LOD: the skipped and lifted quads at half resolution left holes you saw from afar (from the helicopter) */
    static u8 special[16 * 16];
    memset(special, 0, sizeof special);
    for (int tz = 0; tz < tiles && tz < 16; tz++)
        for (int tx = 0; tx < tiles && tx < 16; tx++)
            for (int cz = 0; cz <= TILE_CELLS; cz++)
                for (int cx = 0; cx <= TILE_CELLS; cx++) {
                    int ix = tx * TILE_CELLS + cx, iz = tz * TILE_CELLS + cz;
                    if (ix >= ISL_N || iz >= ISL_N) continue;
                    int i = hf_index(ix, iz);
                    if (g_roof[i] || g_cavem[i] || g_ugm[i])
                        for (int dz = -1; dz <= 1; dz++)
                            for (int dx = -1; dx <= 1; dx++)
                                if (tx + dx >= 0 && tx + dx < 16 && tz + dz >= 0 && tz + dz < 16) special[(tz + dz) * 16 + tx + dx] = 1;
                }
    int nsp = 0;
    for (int k = 0; k < 16 * 16; k++) nsp += special[k];
    LOG("island: %d of %d terrain tiles without LOD (tunnel / cave / space base)", nsp, tiles * tiles);
    for (int tz = 0; tz < tiles; tz++)
        for (int tx = 0; tx < tiles; tx++) {
            int sp = tx < 16 && tz < 16 && special[tz * 16 + tx];
            Model *m = terrain_tile(tx, tz, 1), *lod = sp ? NULL : terrain_tile(tx, tz, 2);
            if (!m) continue;
            Vec3 o = v3(c.x - ISL_HALF + tx * TILE_CELLS * ISL_CELL, 0, c.z - ISL_HALF + tz * TILE_CELLS * ISL_CELL);
            const f32 th = TILE_CELLS * ISL_CELL * 0.5f;
            WorldInst *wi = add_inst(m, m4_translate(o), v3_add(o, v3(th, 10, th)), th * 1.42f + 12.0f);
            if (wi) {
                wi->lod = lod;
                wi->lod_dist = 260.0f;
            }
        }
    road_meshes(0, nloop, 1);
    road_meshes(nloop, ncross, 0);
    road_meshes(nloop + ncross, nentry, 0);
    road_meshes(t1, nt1, 0);
    road_meshes(t2, nt2, 0);
    road_meshes(tu, ntu, 0);
    road_meshes(td, ntd, 0);
    if (ntp) road_meshes(tp, ntp, 0);
    junction_gores();
    mini_island(c);
    desert_island(c);
    gunn_island(c);
    space_base(c);
    ice_planet();
    { /* the road network as a graph: a node every 3 samples, linked along each road (the ring wraps round)
       * and at the junctions (a side road's end node to the nearest node of the road it joins) */
        static short s2n[MAX_PATH];
        int cap = g_npath / 3 + 16;
        g_w->rnode = (Vec3 *)arena_alloc(g_a, sizeof(Vec3) * (size_t)cap, 4);
        g_w->rlink = (short (*)[4])arena_alloc(g_a, sizeof(short) * 4 * (size_t)cap, 2);
        g_w->rnlink = (u8 *)arena_alloc(g_a, (size_t)cap, 1);
        if (g_w->rnode && g_w->rlink && g_w->rnlink) {
            int n = 0;
            for (int p = 0; p < g_npaths; p++) {
                int f = g_pfirst[p], cnt = g_pcount[p], n0 = n;
                for (int k = 0; k < cnt && n < cap; k += 3) {
                    g_w->rnode[n] = v3(c.x + g_path[f + k].x, g_path[f + k].h + 0.45f, c.z + g_path[f + k].z);
                    g_w->rnlink[n] = 0;
                    if (n > n0) { /* along the road */
                        g_w->rlink[n][g_w->rnlink[n]++] = (short)(n - 1);
                        g_w->rlink[n - 1][g_w->rnlink[n - 1]++] = (short)n;
                    }
                    n++;
                }
                for (int k = 0; k < cnt; k++) s2n[f + k] = (short)MIN(n - 1, n0 + (k + 1) / 3);
                if (p == 0 && n - n0 > 2) { /* the ring road is a loop */
                    g_w->rlink[n - 1][g_w->rnlink[n - 1]++] = (short)n0;
                    g_w->rlink[n0][g_w->rnlink[n0]++] = (short)(n - 1);
                }
            }
            for (int j = 0; j < g_njc; j++) { /* junctions */
                const JClip *jc = &g_jc[j];
                int a = s2n[jc->e], b = s2n[jc->mi[jc->mn / 2]];
                if (a == b || g_w->rnlink[a] >= 4 || g_w->rnlink[b] >= 4) continue;
                g_w->rlink[a][g_w->rnlink[a]++] = (short)b;
                g_w->rlink[b][g_w->rnlink[b]++] = (short)a;
            }
            g_w->nrnode = n;
            if (plat_getenv("BRW_SITES")) LOG("road graph: %d nodes, %d junctions", n, g_njc);
        }
    }
    road_fences(0, nloop, 1);
    road_fences(nloop, ncross, 0);
    water();
    volcano_lava();
    lava_platforms();
    { /* the volcano tunnel: two places where a thin stream of lava falls from the roof (the game moves them across the road) */
        int t0 = -1, t1 = -1;
        for (int i = 0; i < nloop; i++)
            if (g_path[i].tunnel) { if (t0 < 0) t0 = i; t1 = i; }
        g_w->nlfall = 0;
        if (t0 >= 0 && t1 - t0 > 12)
            for (int k = 1; k <= 2; k++) {
                int s = t0 + (t1 - t0) * k / 3, a = MAX(s - 1, 0), b = MIN(s + 1, g_npath - 1);
                f32 dx = g_path[b].x - g_path[a].x, dz = g_path[b].z - g_path[a].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
                g_w->lfall[g_w->nlfall] = v3(g_ic.x + g_path[s].x, g_path[s].h + 0.45f, g_ic.z + g_path[s].z);
                g_w->lfall_side[g_w->nlfall++] = v3(-dz / dl, 0, dx / dl);
            }
        g_w->lfall_h = TUN_H;
        if (plat_getenv("BRW_SITES"))
            for (int k = 0; k < g_w->nlfall; k++) LOG("lava fall %d at %.0f %.1f %.0f", k, g_w->lfall[k].x, g_w->lfall[k].y, g_w->lfall[k].z);
    }
    curve_signs(0, nloop);

    for (int i = 0; i < ns; i++) {
        /* face the nearest road: pick the quarter turn whose -z side looks at it */
        int q = 0;
        f32 best = 1e9f;
        for (int k = 0; k < 4; k++) {
            f32 fx = (k == 1) ? -1.0f : (k == 3) ? 1.0f : 0.0f, fz = (k == 0) ? -1.0f : (k == 2) ? 1.0f : 0.0f;
            f32 d = road_dist(sites[i].x + fx * (sites[i].hx + 12), sites[i].z + fz * (sites[i].hz + 12));
            if (d < best) {
                best = d;
                q = k;
            }
        }
        if ((sites[i].kind == 11 || sites[i].kind == 0) && g_w->npatrol < MAX_PATROL) { /* a gang car circles the base (the fort: Governor Broadside's own car, while he is not out on the roads - governor.c) */
            int k = g_w->npatrol++;
            g_w->patrol_c[k] = v3(c.x + sites[i].x, isl_h(sites[i].x, sites[i].z), c.z + sites[i].z);
            g_w->patrol_r[k] = sites[i].kind == 0 ? 36.0f : 42.0f; /* fort: corner radius of the square */
            g_w->patrol_sq[k] = sites[i].kind == 0 ? 84.0f : 0.0f;  /* towers reach 98 from the centre */
            g_w->patrol_grp[k] = sites[i].kind == 0 ? 0 : 14;
        }
        if (sites[i].kind == 9) { /* LR pirate hideout on stilts */
            f32 yaw = (f32)((q + 2) & 3) * 1.5707963f; /* front towards the road */
            int lad0 = g_w->nlad, nct0 = g_nct;
            Vec3 roof_flag = v3(0, -1000.0f, 0);
            place_model(g_m_forbid, 0.8f, g_ic, sites[i].x, sites[i].z, isl_h(sites[i].x, sites[i].z), yaw, 1.0f, 2);
            if (plat_getenv("BRW_SITES")) { Foot ff = model_foot(g_m_forbid); LOG("nest foot c %.0f %.0f h %.0f %.0f (x0.8), yaw %.2f", ff.cx * 0.8f, ff.cz * 0.8f, ff.hx * 0.8f, ff.hz * 0.8f, yaw); }
            if (g_w->nlad >= lad0 + 2) { /* the nest's two rope ladders give its frame: A = from ladder 2 to ladder 1, B across */
                Vec3 t0 = g_w->lad_top[lad0], t1 = g_w->lad_top[lad0 + 1], M = v3_scale(v3_add(t0, t1), 0.5f);
                Vec3 A = v3_norm(v3(t0.x - t1.x, 0, t0.z - t1.z)), B = v3(A.z, 0, -A.x);
                f32 base = g_w->lad_bot[lad0].y;
                { /* crow's nest: a plank platform over the barrel's rim - you climb out on top of it, not into it */
                    f32 rim = M.y;
                    for (int t = nct0; t < g_nct; t++) {
                        const u16 *ix = &g_ct[t].a;
                        for (int v = 0; v < 3; v++) {
                            Vec3 q = g_cv[ix[v]];
                            f32 dx = q.x - M.x, dz = q.z - M.z;
                            if (dx * dx + dz * dz < 5.0f * 5.0f && q.y > M.y - 2.0f && q.y < M.y + 10.0f) rim = MAX(rim, q.y);
                        }
                    }
                    if (plat_getenv("BRW_SITES")) LOG("nest: ladder top %.1f, collision rim %.1f", M.y, rim);
                    rim = MAX(rim, M.y + 9.4f); /* the barrel's walls reach higher than their collision (tops are lowered) */
                    Vec3 c0 = v3_add(v3_add(M, v3_scale(A, -9)), v3_scale(B, -9)), c1 = v3_add(v3_add(M, v3_scale(A, 9)), v3_scale(B, -9));
                    Vec3 c2 = v3_add(v3_add(M, v3_scale(A, 9)), v3_scale(B, 9)), c3 = v3_add(v3_add(M, v3_scale(A, -9)), v3_scale(B, 9));
                    c0.y = c1.y = c2.y = c3.y = rim;
                    cquad(c0, c1, c2, c3, S_ROAD);
                    Mat4 xf = {{B.x, 0, B.z, 0, 0, 1, 0, 0, A.x, 0, A.z, 0, M.x, rim, M.z, 1}};
                    if (g_nest) add_inst(g_nest, xf, v3(M.x, rim, M.z), 12.0f);
                    for (int L = lad0; L < lad0 + 2 && g_ladder; L++) { /* short wooden ladders from the rope ladders up to it */
                        Vec3 t = g_w->lad_top[L], o = g_w->lad_out[L], sx = v3(o.z, 0, -o.x);
                        f32 k = (rim + 0.6f - t.y) / 27.5f;
                        Mat4 lx = {{sx.x, 0, sx.z, 0, 0, k, 0, 0, o.x, 0, o.z, 0, t.x - o.x * 0.35f, t.y - 0.5f, t.z - o.z * 0.35f, 1}};
                        add_inst(g_ladder, lx, v3(t.x, (t.y + rim) * 0.5f, t.z), 8.0f);
                        g_w->lad_top[L].y = rim + 0.1f;
                    }
                    add_wspot(v3_add(v3(M.x, rim + 0.3f, M.z), v3_scale(B, 4.5f)), WSPOT_MUSKET); /* the pirate musket up here (no power-up) */
                    ba_set(BA_NEST, v3(M.x, rim, M.z), 9.0f, 9.0f, 0); /* round 69: a rope bridge anchor (its sides are open) */
                    g_nest_a = A, g_nest_b = B, g_nest_ok = 1, g_nest_lad0 = lad0;
                }
                if (plat_getenv("BRW_ROOFDBG")) /* test: the nest's collision vertices high up, in its (a, b) frame */
                    for (int t = nct0; t < g_nct; t++) {
                        const u16 *ix = &g_ct[t].a;
                        for (int v = 0; v < 3; v++) {
                            Vec3 q = g_cv[ix[v]];
                            if (q.y < base + 38.0f) continue;
                            f32 dx = q.x - M.x, dz = q.z - M.z;
                            LOG("roofdbg a %.1f b %.1f y %.1f", dx * A.x + dz * A.z, dx * B.x + dz * B.z, q.y - base);
                        }
                    }
                { /* the block at the end has an open shaft in its roof (a = -17.5..4, b = -27..-16): a plank lid */
                    f32 a0 = -17.5f, a1 = 4.0f, b0 = -27.0f, b1 = -16.0f, ly = base + 48.4f;
                    Vec3 q[4];
                    f32 ab[4][2] = {{a0, b0}, {a1, b0}, {a1, b1}, {a0, b1}};
                    for (int k = 0; k < 4; k++) q[k] = v3(M.x + A.x * ab[k][0] + B.x * ab[k][1], ly, M.z + A.z * ab[k][0] + B.z * ab[k][1]);
                    /* the floor: the whole top of the block (a -23..9.5, b -41.5..-10), not just over the shaft - he fell through beside it */
                    f32 fa0 = -23.25f, fa1 = 9.25f, fb0 = -41.5f, fb1 = -10.0f;
                    f32 fab[4][2] = {{fa0, fb0}, {fa1, fb0}, {fa1, fb1}, {fa0, fb1}};
                    Vec3 fq[4];
                    for (int k = 0; k < 4; k++) fq[k] = v3(M.x + A.x * fab[k][0] + B.x * fab[k][1], ly, M.z + A.z * fab[k][0] + B.z * fab[k][1]);
                    cquad(fq[0], fq[1], fq[2], fq[3], S_ROAD);
                    { /* the whole shaft solid: walls all round it from the ground up (nobody gets inside) */
                        Vec3 mn = q[0], mx = q[0];
                        for (int k = 1; k < 4; k++) {
                            mn = v3(MIN(mn.x, q[k].x), 0, MIN(mn.z, q[k].z));
                            mx = v3(MAX(mx.x, q[k].x), 0, MAX(mx.z, q[k].z));
                        }
                        cbox(v3(mn.x, base - 2.0f, mn.z), v3(mx.x, ly - 0.05f, mx.z));
                    }
                    { /* the big Jolly Roger stands on this roof (it used to hang in the air over the crow's nest) */
                        Vec3 c = v3_scale(v3_add(q[0], q[2]), 0.5f);
                        roof_flag = v3(c.x, ly + 0.3f, c.z);
                        if (plat_getenv("BRW_SITES")) LOG("pirate musket at %.0f %.1f %.0f", g_w->wspot[0].p.x, g_w->wspot[0].p.y, g_w->wspot[0].p.z);
                        brick_prop(BP_FLAME, v3(c.x - A.x * 4.5f, ly + 0.3f, c.z - A.z * 4.5f), 0.0f); /* a light up on the hideout */
                        /* 21-12: LR's parrot high up on a corner of the roof (not the minigun's corner), a treasure map by the light */
                        Vec3 pc = v3(M.x + A.x * 6.5f + B.x * -38.5f, ly + 0.3f, M.z + A.z * 6.5f + B.z * -38.5f);
                        int nb = g_w->nbrk;
                        bpl_prop("Sprtprt", "black", pc, v3_sub(A, B), 0.5f, 1);
                        g_w->parrot = g_w->nbrk > nb ? g_w->nbrk : 0;
                        bpl_prop("L81423", "brown", v3(c.x + A.x * 4.5f, ly + 0.3f, c.z + A.z * 4.5f), B, 1.2f, 1);
                    }
                    if (g_lid) {
                        Vec3 c = v3_scale(v3_add(fq[0], fq[2]), 0.5f);
                        Mat4 xf = {{B.x, 0, B.z, 0, 0, 1, 0, 0, A.x, 0, A.z, 0, c.x, ly, c.z, 1}};
                        add_inst(g_lid, xf, c, 14.0f);
                    }
                }
                if (g_w->nlad < 48 && g_ladder) { /* the hanging bridge ends at a wall: a ladder up to the roof */
                    int L = g_w->nlad++;
                    /* at the end of the bridge (its centre line a = -8.3), against the wall the bridge runs into (b = -11.2),
                     * the climber on the bridge side (+B) */
                    Vec3 lb = v3_add(v3_add(v3(M.x, 0, M.z), v3_scale(A, -8.3f)), v3_scale(B, -9.3f)); /* (outside the wall face at b -10) */
                    g_w->lad_bot[L] = v3(lb.x, base + 22.4f, lb.z);
                    g_w->lad_top[L] = v3(lb.x, base + 48.5f, lb.z);
                    g_w->lad_out[L] = B;
                    Vec3 vp = v3_sub(lb, v3_scale(B, 0.2f));
                    Mat4 xf = {{-A.x, 0, -A.z, 0, 0, 1, 0, 0, B.x, 0, B.z, 0, vp.x, base + 22.0f, vp.z, 1}};
                    add_inst(g_ladder, xf, v3(vp.x, base + 36.0f, vp.z), 16.0f);
                    if (plat_getenv("BRW_SITES")) LOG("bridge ladder: %.0f %.1f %.0f -> %.1f", lb.x, base + 22.4f, lb.z, base + 48.5f);
                    if (plat_getenv("BRW_SITES")) LOG("nest frame: M %.1f %.1f A %.2f %.2f B %.2f %.2f base %.1f", M.x, M.z, A.x, A.z, B.x, B.z, base);
                }
            }
            { /* a merchant who sells pirate soldiers at every nest */
                {
                    f32 a = 3.9f, r = sites[i].hx * 0.55f, px = sites[i].x + cosf(a) * r, pz = sites[i].z + sinf(a) * r;
                    add_post(v3(g_ic.x + px, isl_h(px, pz) + 0.2f, g_ic.z + pz), cosf(a), sinf(a), POST_MERCHANT, 12, 0);
                    post_fixed();
                }
            }
            { /* a plank palisade round the base, an opening in the middle of every side */
                f32 ca = cosf(yaw), sa = sinf(yaw), HA = BASE_HA, HB = 62.0f, GW = 7.0f; /* (HA 74 until round 43: the two watchtowers are inside now) */
                Vec3 ax = v3(ca, 0, -sa), bz = v3(sa, 0, ca); /* the model's x and z axes */
                for (int side = 0; side < 4; side++)
                    for (int half = -1; half <= 1; half += 2) {
                        f32 u0, v0, u1, v1;
                        if (side < 2) { f32 v = side ? HB : -HB; u0 = half * HA; u1 = half * GW; v0 = v1 = v; }
                        else { f32 u = side == 3 ? HA : -HA; v0 = half * HB; v1 = half * GW; u0 = u1 = u; }
                        f32 px0 = sites[i].x + ax.x * u0 + bz.x * v0, pz0 = sites[i].z + ax.z * u0 + bz.z * v0;
                        f32 px1 = sites[i].x + ax.x * u1 + bz.x * v1, pz1 = sites[i].z + ax.z * u1 + bz.z * v1;
                        fence_line(v3(g_ic.x + px0, isl_h(px0, pz0), g_ic.z + pz0), v3(g_ic.x + px1, isl_h(px1, pz1), g_ic.z + pz1), 1);
                    }
                { /* (the electric fence to buy is gone - round 39, the player did not like it) */
                    g_w->base_c = v3(g_ic.x + sites[i].x, isl_h(sites[i].x, sites[i].z), g_ic.z + sites[i].z);
                    g_w->base_ax = ax;
                    g_w->base_ha = HA, g_w->base_hb = HB;
                    { /* 18-12: the fence's ring - 1.6 in from the palisade; a point on a road or its pavement moves further in
                       * (along its side's inward normal, the corners along the diagonal) until it is clear */
                        f32 ha = HA - 1.6f, hb = HB - 1.6f;
                        for (int k = 0; k < 160; k++) {
                            int side = k / 40, j = k % 40;
                            f32 t = -1.0f + j / 20.0f, u, v, nu, nv;
                            if (side == 0) u = t * ha, v = -hb, nu = 0, nv = 1;
                            else if (side == 1) u = ha, v = t * hb, nu = -1, nv = 0;
                            else if (side == 2) u = -t * ha, v = hb, nu = 0, nv = -1;
                            else u = -ha, v = -t * hb, nu = 1, nv = 0;
                            f32 rl = sqrtf(u * u + v * v); /* in towards the middle (radially: the ring keeps its order round) */
                            nu = -u / rl, nv = -v / rl;
                            int last = -1; /* the last step in (of 90) on a road / pavement: the point goes just past it (a road
                                            * crossing the base's corner inside the palisade: the fence follows its inner edge) */
                            for (int st = 0; st <= 90 && g_npath; st++) {
                                f32 uu = u + nu * st, vv = v + nv * st;
                                if (road_dist(sites[i].x + ax.x * uu + bz.x * vv, sites[i].z + ax.z * uu + bz.z * vv) < ROAD_HW + 3.0f) last = st;
                            }
                            f32 uu = u + nu * (last + 1), vv = v + nv * (last + 1);
                            f32 lx = sites[i].x + ax.x * uu + bz.x * vv, lz = sites[i].z + ax.z * uu + bz.z * vv;
                            if (plat_getenv("BRW_SITES") && last >= 0) LOG("base fence point %d moved in %d", k, last + 1);
                            g_w->base_fl[k] = v3(g_ic.x + lx, isl_h(lx, lz), g_ic.z + lz);
                        }
                    }
                    { /* 18-12: the base's fence to buy (basefence.c) - by the gate nearest the road, inside, beside the opening */
                        f32 sg = road_dist(sites[i].x + bz.x * HB, sites[i].z + bz.z * HB) < road_dist(sites[i].x - bz.x * HB, sites[i].z - bz.z * HB) ? 1.0f : -1.0f;
                        f32 fu = GW + 7.0f, fv = sg * (HB - 6.0f);
                        f32 fx = sites[i].x + ax.x * fu + bz.x * fv, fz = sites[i].z + ax.z * fu + bz.z * fv;
                        const Mat4 *sx = g_cxf;
                        g_cxf = NULL;
                        add_build(BUILD_FENCE, v3(g_ic.x + fx, isl_h(fx, fz), g_ic.z + fz), yaw + (sg > 0 ? 1.5707963f : -1.5707963f), v3(0, 0, 0), -1);
                        g_cxf = sx;
                        if (plat_getenv("BRW_SITES")) LOG("base fence for sale at %.0f %.0f", g_ic.x + fx, g_ic.z + fz);
                    }
                    { /* round 71: a blank sign in front of the base at the player's spot (-1457, -41), facing the nearest road
                       * (down the slope of the road distance) - Redbeard writes on it: game/signboard.c */
                        f32 bx = -1457.0f - g_ic.x, bz2 = -41.0f - g_ic.z, best = road_dist(bx, bz2);
                        f32 gx = road_dist(bx + 1.0f, bz2) - road_dist(bx - 1.0f, bz2), gz = road_dist(bx, bz2 + 1.0f) - road_dist(bx, bz2 - 1.0f);
                        f32 byaw = atan2f(-gx, -gz);
                        g_w->sign_at = v3(g_ic.x + bx, isl_h(bx, bz2), g_ic.z + bz2);
                        g_w->sign_yaw = byaw;
                        f32 cy = cosf(byaw), sy = sinf(byaw); /* the two posts: walls (the board's side = (cos, 0, -sin)) */
                        const Mat4 *sx = g_cxf;
                        g_cxf = NULL; /* (world space) */
                        for (int k = -1; k <= 1; k += 2) {
                            Vec3 c = v3_add(g_w->sign_at, v3(cy * 7.9f * k, 0, -sy * 7.9f * k)); /* (signboard.c: 6.1 x SIGN_SCALE 1.3) */
                            cbox(v3_add(c, v3(-0.6f, -1.0f, -0.6f)), v3_add(c, v3(0.6f, 10.0f, 0.6f)));
                        }
                        g_cxf = sx;
                        if (plat_getenv("BRW_SITES")) LOG("sign: %.0f %.1f %.0f yaw %.2f (road %.0f away)", g_w->sign_at.x, g_w->sign_at.y, g_w->sign_at.z, byaw, best);
                    }
                    { /* the treasure table (round 36) by the palisade on the +v side, and 7 empty pirate places for the
                       * ones Redbeard frees from the cages (locked: posts[].pad bit 4 until the game says so) */
                        f32 tu = 34.0f, tv = HB - 12.0f;
                        f32 tx = sites[i].x + ax.x * tu + bz.x * tv, tz = sites[i].z + ax.z * tu + bz.z * tv;
                        g_w->table_c = v3(g_ic.x + tx, isl_h(tx, tz), g_ic.z + tz);
                        g_w->table_yaw = yaw;
                        MeshBuilder tm; /* a long wooden table (4 places) and a board behind it: PIRATSKATTE */
                        if (mb_begin(&tm, g_a, 12.0f)) {
                            mb_box(&tm, v3(-6.5f, 2.2f, -2.0f), v3(6.5f, 2.6f, 2.0f), 0x8a5a28);
                            for (int k = 0; k < 4; k++) mb_box(&tm, v3((k & 1) ? 5.6f : -6.2f, -0.5f, (k & 2) ? 1.3f : -1.9f), v3((k & 1) ? 6.2f : -5.6f, 2.2f, (k & 2) ? 1.9f : -1.3f), 0x5a3a20);
                            for (int k = 0; k < 4; k++) mb_box(&tm, v3(-5.2f + k * 3.0f, 2.6f, -0.9f), v3(-3.8f + k * 3.0f, 2.7f, 0.9f), 0xC91A09); /* the red cloths */
                            mb_box(&tm, v3(-7.2f, -0.5f, 2.6f), v3(-6.8f, 7.2f, 3.0f), 0x5a3a20);
                            mb_box(&tm, v3(6.8f, -0.5f, 2.6f), v3(7.2f, 7.2f, 3.0f), 0x5a3a20);
                            mb_box(&tm, v3(-7.0f, 4.0f, 2.6f), v3(7.0f, 6.8f, 2.9f), 0xF2E0B0);
                            sign_letters(&tm, "PIRATE TREASURE", 0, 4.7f, 2.55f, 0.31f, 0x7a1a10);
                            Model *tmod = mb_finish(&tm, "treasure table");
                            f32 cy = cosf(yaw), sy = sinf(yaw);
                            Mat4 txf = {{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, g_w->table_c.x, g_w->table_c.y, g_w->table_c.z, 1}};
                            if (tmod) add_inst(tmod, txf, v3_add(g_w->table_c, v3(0, 3, 0)), 9.0f);
                            cbox(v3_add(g_w->table_c, v3(-4.0f, 0, -4.0f)), v3_add(g_w->table_c, v3(4.0f, 2.6f, 4.0f)));
                        }
                        for (int k = 0; k < 10; k++) { /* (20-12: 10 - the 3 roof cages' + the car park's pirates live in a 2nd row) */
                            f32 pu = k < 6 ? -50.0f + k * 15.0f : -42.5f + (k - 6) * 15.0f, pv = HB - (k < 6 ? 24.0f : 36.0f) + (k & 1) * 6.0f;
                            f32 px = sites[i].x + ax.x * pu + bz.x * pv, pz = sites[i].z + ax.z * pu + bz.z * pv;
                            for (int t = 0; t < 8 && in_park(px, pz, 4.0f); t++) pv -= 6.0f, px = sites[i].x + ax.x * pu + bz.x * pv, pz = sites[i].z + ax.z * pu + bz.z * pv;
                            const Mat4 *sx = g_cxf;
                            g_cxf = NULL;
                            add_post(v3(g_ic.x + px, isl_h(px, pz), g_ic.z + pz), ax.x, ax.z, POST_GANG, 12 /* (the pirates) */, 1);
                            g_cxf = sx;
                            g_w->posts[g_w->nposts - 1].pad |= 4;
                            g_w->cage_post[k] = g_w->nposts - 1;
                        }
                    }
                    f32 su = -30.0f, sv = HB - 14.0f; /* the singing pirate's barrel (round 36), inside on the +v side */
                    f32 sx = sites[i].x + ax.x * su + bz.x * sv, sz = sites[i].z + ax.z * su + bz.z * sv;
                    add_build(BUILD_SINGER, v3(g_ic.x + sx, isl_h(sx, sz), g_ic.z + sz), yaw, v3(0, 0, 0), -1);
                }
                for (int side = 0; side < 4; side++) /* skull posts by the openings */
                    for (int sd = -1; sd <= 1; sd += 2) {
                        f32 u = side < 2 ? sd * GW : (side == 3 ? HA : -HA), v = side < 2 ? (side ? HB : -HB) : sd * GW;
                        f32 px = sites[i].x + ax.x * u + bz.x * v, pz = sites[i].z + ax.z * u + bz.z * v;
                        brk_begin();
                        place_pirate_flag(px, pz, isl_h(px, pz), yaw + side * 1.5707963f, 0.8f);
                        brk_end(1.5f);
                    }
            }
            { /* light in the base (round 30): two street lamps inside the palisade on every side, flame bricks by the hideout */
                f32 ca = cosf(yaw), sa = sinf(yaw), HA = BASE_HA, HB = 62.0f;
                Vec3 ax = v3(ca, 0, -sa), bz = v3(sa, 0, ca);
                const f32 L[8][2] = {{-40, -HB + 2.5f}, {40, -HB + 2.5f}, {-40, HB - 5}, {40, HB - 5},
                                            {-HA + 5, -14}, {-HA + 5, 30}, {HA - 5, -30}, {HA - 5, 30}};
                for (int k = 0; k < 8; k++) {
                    f32 px = sites[i].x + ax.x * L[k][0] + bz.x * L[k][1], pz = sites[i].z + ax.z * L[k][0] + bz.z * L[k][1];
                    if (near_road_w(v3(g_ic.x + px, 0, g_ic.z + pz))) continue; /* (round 45: the wider palisade put one on the road) */
                    f32 by = g_by;
                    g_by = isl_h(px, pz);
                    town_lamp(v3(g_ic.x, 0, g_ic.z), px, pz);
                    g_by = by;
                }
                static const f32 F[3][2] = {{-12, -24}, {12, -24}, {-30, 8}};
                for (int k = 0; k < 3; k++) {
                    f32 px = sites[i].x + ax.x * F[k][0] + bz.x * F[k][1], pz = sites[i].z + ax.z * F[k][0] + bz.z * F[k][1];
                    f32 dx = g_ic.x + px - (-1358.0f), dz = g_ic.z + pz - (-86.0f);
                    if (dx * dx + dz * dz < 9.0f * 9.0f) px = -1343.0f - g_ic.x, pz = -71.0f - g_ic.z; /* (it stood in front of the ladder: the player's spot) */
                    if (plat_getenv("BRW_SITES")) LOG("base flame brick %d at %.0f %.0f", k, g_ic.x + px, g_ic.z + pz);
                    brick_prop(BP_FLAME, v3(g_ic.x + px, isl_h(px, pz), g_ic.z + pz), yaw);
                }
            }
            { /* the car park: south-west of the hideout, in from the south gate (cars kept there when he respawns) */
                f32 ca = cosf(yaw), sa = sinf(yaw);
                parking_lot(sites[i].x, sites[i].z, v3(ca, 0, -sa), v3(sa, 0, ca), -68.0f, 26.0f, -57.0f, -25.0f, -9.0f, 9.0f); /* (+4 bays past the gate, round 30) */
                heli_pad(-1329.0f, -102.0f); /* two helicopter pads */
                heli_pad(-1325.0f, -24.0f);
                add_wspot(v3(-1348.0f, 57.0f, -56.0f), WSPOT_PISTOL); /* up on the hideout's end block: a pistol to pick up (the player's spot) */
                add_post(v3(-1331.0f, 57.0f, -56.0f), -1.0f, 0.0f, POST_GANG, 12, 1); /* and a pirate keeping watch up there */
                post_fixed();
                { /* a minigun to buy off the south-east corner: at the end of a plank out over the edge, so it can shoot straight down all round */
                    MeshBuilder pm;
                    const f32 s2 = 0.7071f, L0 = -3.5f, L1 = 9.6f, HW = 2.4f;
                    if (mb_begin(&pm, g_a, 14.0f)) {
                        Mat4 px = {{s2, 0, s2, 0, 0, 1, 0, 0, -s2, 0, s2, 0, -1324.8f, 57.0f, -35.3f, 1}}; /* (x out along the plank) */
                        mb_box(&pm, v3(L0, 0.02f, -HW), v3(L1, 0.32f, HW), 0x8a5a2c);
                        mb_box(&pm, v3(L0 + 0.3f, 0.32f, -HW), v3(L0 + 0.8f, 0.45f, HW), 0x4a2c14);
                        mb_box(&pm, v3(1.0f, -0.6f, -1.5f), v3(L1 - 1.0f, 0.02f, -1.0f), 0x5e3c1c); /* two beams under it */
                        mb_box(&pm, v3(1.0f, -0.6f, 1.0f), v3(L1 - 1.0f, 0.02f, 1.5f), 0x5e3c1c);
                        add_inst(mb_finish(&pm, "minigun plank"), px, v3(-1324.8f + s2 * 3.0f, 57.0f, -35.3f + s2 * 3.0f), 9.0f);
                        Vec3 q[4] = {m4_point(&px, v3(L0, 0.32f, -HW)), m4_point(&px, v3(L0, 0.32f, HW)), m4_point(&px, v3(L1, 0.32f, HW)), m4_point(&px, v3(L1, 0.32f, -HW))};
                        cquad(q[0], q[1], q[2], q[3], S_ROAD);
                    }
                    add_build(BUILD_MINIGUN, v3(-1324.8f + s2 * 8.0f, 57.32f, -35.3f + s2 * 8.0f), -0.785f, v3(0, 0, 0), -1);
                }
                { /* 20-12 (the player's spot): a minigun pirate behind sandbags in the base (BUILD_NEST, 3 gold) */
                    const f32 nx = -1299.0f, nz = -19.0f;
                    add_build(BUILD_NEST, v3(nx, isl_h(nx - g_ic.x, nz - g_ic.z), nz), 0.0f, v3(0, 0, 0), -1);
                    if (plat_getenv("BRW_SITES")) LOG("sandbag nest at %.0f %.1f %.0f", nx, isl_h(nx - g_ic.x, nz - g_ic.z), nz);
                }
                minigun_gantry(-1389.0f, -120.0f, -1347.0f, -112.0f); /* 20-12 (the player's spots): the minigun gantry over the far road */
                for (int j = 0; j < ns; j++) { /* round 43: a pirate sniper to buy in each watchtower inside the palisade (rack at its foot) */
                    if (sites[j].kind != 18) continue;
                    f32 dx = sites[j].x - sites[i].x, dz = sites[j].z - sites[i].z;
                    if (dx * dx + dz * dz > (BASE_HA + 10.0f) * (BASE_HA + 10.0f)) continue;
                    Vec3 tp = v3(g_ic.x + sites[j].x, isl_h(sites[j].x, sites[j].z), g_ic.z + sites[j].z);
                    add_build(BUILD_SNIPER, tp, atan2f(dz, -dx), v3(0, 0, 0), -1);
                    if (plat_getenv("BRW_SITES")) LOG("sniper tower at %.0f %.1f %.0f", tp.x, tp.y, tp.z);
                }
            }
            { /* a cannon to buy between the hideout and the palisade, on the road side, pointing out */
                f32 ca = cosf(yaw), sa = sinf(yaw);
                Vec3 ax = v3(ca, 0, -sa), bz = v3(sa, 0, ca);
                f32 sg = road_dist(sites[i].x + bz.x * 60, sites[i].z + bz.z * 60) < road_dist(sites[i].x - bz.x * 60, sites[i].z - bz.z * 60) ? 1.0f : -1.0f;
                for (int cn = 1; cn <= 1 && g_cannon_spot.y > -999.0f; cn += 2) { /* (one for now) */
                    Foot ff = model_foot(g_m_forbid); /* the hideout overhangs its stilts: keep clear of it */
                    f32 zlo = (g_m_forbid->h->bmin[2] - ff.cz) * 0.8f, zhi = (g_m_forbid->h->bmax[2] - ff.cz) * 0.8f;
                    f32 u = cn * 24.0f, v = sg > 0 ? zhi + 6.0f : zlo - 6.0f;
                    if (plat_getenv("BRW_SITES")) LOG("nest overhang z %.0f..%.0f, cannon at v %.0f", zlo, zhi, v);
                    f32 px = sites[i].x + ax.x * u + bz.x * v, pz = sites[i].z + ax.z * u + bz.z * v;
                    px = g_cannon_spot.x; pz = g_cannon_spot.z; /* on its hill */
                    f32 ox = px - sites[i].x, oz = pz - sites[i].z, ol = sqrtf(ox * ox + oz * oz) + 1e-3f;
                    f32 oyaw = atan2f(-oz / ol, ox / ol); /* +x of the cannon = out, away from the hideout */
                    Vec3 bp = v3(g_ic.x + px, isl_h(px, pz), g_ic.z + pz);
                    add_build(BUILD_CANNON, bp, oyaw, bp, -1); /* the gunner is part of the cannon (drawn by the game) */
                }
            }
            for (int k = 0; k < 9; k++) { /* the friendly pirate gang hangs about the base */
                f32 a = k * 0.6981317f + 0.6f, r = sites[i].hx * (k & 1 ? 0.85f : 0.65f);
                f32 px = sites[i].x + cosf(a) * r, pz = sites[i].z + sinf(a) * r;
                for (int t = 0; t < 16 && in_park(px, pz, 5.0f); t++) { /* not on the car park: further round */
                    a += 0.25f;
                    px = sites[i].x + cosf(a) * r;
                    pz = sites[i].z + sinf(a) * r;
                }
                { /* fewer of them crowding round (-1346, -72) - two of those stand round (-1360, -20) instead */
                    static int moved;
                    static const f32 to[2][2] = {{-1364.0f, -14.0f}, {-1352.0f, -26.0f}};
                    f32 wx = g_ic.x + px - (-1346.0f), wz = g_ic.z + pz - (-72.0f);
                    if (k == 0) moved = 0;
                    if (moved < 2 && wx * wx + wz * wz < 16.0f * 16.0f) {
                        px = to[moved][0] - g_ic.x;
                        pz = to[moved][1] - g_ic.z;
                        moved++;
                    }
                }
                add_post(v3(g_ic.x + px, isl_h(px, pz) + 0.2f, g_ic.z + pz), cosf(a), sinf(a), POST_GANG, 12, 1);
            }
            if (roof_flag.y > -999.0f) /* a big Jolly Roger on the roof */
                place_pirate_flag(roof_flag.x - g_ic.x, roof_flag.z - g_ic.z, roof_flag.y, yaw, 2.0f);
            for (int k = 0; k < 7 && g_npalms; k++) { /* palms round it */
                f32 a = k * 0.8975979f + frnd(-0.2f, 0.2f), r = BASE_HA + 18.0f + frnd(0, 14); /* outside the palisade */
                f32 px = sites[i].x + cosf(a) * r, pz = sites[i].z + sinf(a) * r, ph = isl_h(px, pz);
                if (ph < 0.6f || road_dist(px, pz) < ROAD_HW + 3) continue;
                Model *pm = g_palms[(k + i) % g_npalms];
                place_model(pm, frnd(0.6f, 0.95f), g_ic, px, pz, ph, frnd(0, 6.28f), 1.0f, 1);
            }
            continue;
        }
        place_building(sites[i].kind, sites[i].x, sites[i].z, q, sites[i].hx);
        if (sites[i].kind == 4 && g_w->walk && g_w->nwalk + 120 < MAX_WALK && g_w->nhot < 4) {
            /* market: aisles between the stalls and a ring round them, busy with people */
            int h = g_w->nhot++, f0 = g_w->nwalk;
            f32 by = isl_h(sites[i].x, sites[i].z) + 0.3f;
            static const f32 lanes[4][4] = {{-17, -17, 17, -17}, {17, -17, 17, 17}, {17, 17, -17, 17}, {-17, 17, -17, -17}};
            for (int e = 0; e < 4; e++) /* the ring */
                for (int t = 0; t < 12; t++) {
                    f32 f = t / 12.0f, lx = lanes[e][0] + (lanes[e][2] - lanes[e][0]) * f,
                        lz = lanes[e][1] + (lanes[e][3] - lanes[e][1]) * f;
                    g_w->walk[g_w->nwalk] = v3(c.x + sites[i].x + lx, by, c.z + sites[i].z + lz);
                    g_w->walk_brk[g_w->nwalk++] = 0;
                }
            g_w->walk_brk[g_w->nwalk - 1] = 1;
            for (int ax = 0; ax < 2; ax++) { /* the two aisles crossing the square */
                for (int t = 0; t <= 12; t++) {
                    f32 v = -18.0f + t * 3.0f;
                    g_w->walk[g_w->nwalk] = v3(c.x + sites[i].x + (ax ? v : 0.5f), by, c.z + sites[i].z + (ax ? -0.5f : v));
                    g_w->walk_brk[g_w->nwalk++] = 0;
                }
                g_w->walk_brk[g_w->nwalk - 1] = 1;
            }
            g_w->hot_c[h] = v3(c.x + sites[i].x, by, c.z + sites[i].z);
            g_w->hot_first[h] = f0;
            g_w->hot_n[h] = g_w->nwalk - f0;
        }
        { /* a footpath round the building for pedestrians (on the plinth's edge) */
            int k = sites[i].kind;
            f32 px = k == 1 ? 30 : (k == 2 || k == 10) ? 20 : (k == 4 || k == 11) ? 24 : k == 7 ? 20 : 0;
            f32 pz = k == 1 ? 26 : (k == 2 || k == 10) ? 19 : (k == 4 || k == 11) ? 24 : k == 7 ? 16 : 0;
            if (px > 0 && g_w->walk && g_w->walk_brk && g_w->nwalk + 48 < MAX_WALK) {
                f32 cq = (q == 0) ? 1 : (q == 2) ? -1 : 0, sq = (q == 1) ? 1 : (q == 3) ? -1 : 0;
                f32 by = isl_h(sites[i].x, sites[i].z) + 0.12f;
                f32 lc[5][2] = {{-px, -pz}, {px, -pz}, {px, pz}, {-px, pz}, {-px, -pz}};
                for (int e = 0; e < 4; e++) {
                    int steps = (int)(sqrtf((lc[e + 1][0] - lc[e][0]) * (lc[e + 1][0] - lc[e][0]) +
                                            (lc[e + 1][1] - lc[e][1]) * (lc[e + 1][1] - lc[e][1])) / 8.0f) + 1;
                    for (int t = 0; t < steps; t++) {
                        f32 f = (f32)t / steps, lx = lc[e][0] + (lc[e + 1][0] - lc[e][0]) * f,
                            lz = lc[e][1] + (lc[e + 1][1] - lc[e][1]) * f;
                        f32 wx = cq * lx + sq * lz, wz = -sq * lx + cq * lz; /* same turn as the building */
                        f32 gy = MAX(by, isl_h(sites[i].x + wx, sites[i].z + wz));
                        g_w->walk[g_w->nwalk] = v3(c.x + sites[i].x + wx, gy, c.z + sites[i].z + wz);
                        g_w->walk_brk[g_w->nwalk++] = 0;
                    }
                }
                g_w->walk_brk[g_w->nwalk - 1] = 1;
            }
        }
    }
    footpaths(sites, ns, -1404.0f - g_ic.x, 330.0f - g_ic.z, 140.0f); /* the café and the houses round it (the player's spot) */
    park_house(); /* 16-12: the car park house (gen/parkhouse.c; before the clutter) */
    race_site(); /* 20-12: the island race's flag and podium (gen/race.c) */
    g_cem_on = 0;
    coast_walk(sites, ns); /* 16-12: the promenade along the south-east coast (before the clutter: nothing put on it) */
    beach_path();
    cemetery();
    fort_paths(sites, ns); /* in and round the admiral's fort, from both roads (round 36) */
    place_cages();         /* the captured pirates (round 36) */
    robin_tree(-1198.0f, 50.0f, 0); /* round 69: Robin Hood's base (the player's spot) */
    if (g_witch_lx < 1e8f) robin_tree(g_ic.x + g_witch_lx, g_ic.z + g_witch_lz, 1); /* round 69: the witch's tree (where the house was) */
    build_bridges(); /* round 69: the volcano's perch, the town tower and the rope bridges between all the high places */
    g_bch_old = 1; /* the scattering: decided by the heights before the beach (the same rnd() as without it) */
    /* palms along the roads and on the beaches, barrels/boxes at the trading posts */
    for (int k = 0; k < 140; k++) {
        f32 x = frnd(-ISL_HALF + 20, ISL_HALF - 40), z = frnd(-ISL_HALF + 20, ISL_HALF - 20), h = isl_h(x, z);
        f32 rdist = road_dist(x, z);
        if (h < 0.8f || h > 30.0f || rdist < ROAD_HW + 3 || rdist > 60 || !site_free(sites, ns, x, z, 4)) continue;
        if (in_park(x, z, 6.0f)) continue; /* (the pirates' car park) */
        g_by = h;
        prop(v3(g_ic.x, 0, g_ic.z), (k % 3 == 0) ? (int)(rnd() % 2) : 4, x, z);
    }
    g_by = CURB;
    /* palms everywhere: town, beaches, hills (not on roads, sites or the volcano) */
    for (int k = 0, placed = 0; k < 2000 && placed < 230 && g_npalms; k++) {
        f32 x = frnd(-ISL_HALF + 15, ISL_HALF - 60), z = frnd(-ISL_HALF + 15, ISL_HALF - 15), h = isl_h(x, z);
        if (h < 0.7f || h > 45.0f || road_dist(x, z) < ROAD_HW + 5 || !site_free(sites, ns, x, z, 3)) continue;
        if (in_park(x, z, 6.0f)) continue; /* (the pirates' car park) */
        if ((x / KS - VOL_X) * (x / KS - VOL_X) + (z / KS - VOL_Z) * (z / KS - VOL_Z) < 110.0f * 110.0f) continue;
        Vec3 nn = v3(isl_h(x - 3, z) - isl_h(x + 3, z), 6.0f, isl_h(x, z - 3) - isl_h(x, z + 3));
        if (v3_norm(nn).y < 0.8f) continue; /* not on cliffs */
        { /* 19-12 (3: a leaf came through the car park house's roof wall): a palm close to it steps out to 17 away (the same
           * rnd() as before - the rest of the island stays) */
            f32 wx = g_ic.x + x, wz = g_ic.z + z, M = 17.0f;
            if (wx > PK_X0 - M && wx < PK_X1 + M && wz > PK_Z0 - M && wz < PK_Z1 + M) {
                f32 dl = wx - (PK_X0 - M), dr = (PK_X1 + M) - wx, dn = wz - (PK_Z0 - M), df = (PK_Z1 + M) - wz, mn = MIN(MIN(dl, dr), MIN(dn, df));
                if (mn == dl) x -= dl; else if (mn == dr) x += dr; else if (mn == dn) z -= dn; else z += df;
                h = isl_h(x, z);
                if (road_dist(x, z) < ROAD_HW + 5 || h < 0.7f) { frnd(0, 1), frnd(0, 1); continue; } /* (nowhere to go: left out) */
            }
        }
        place_model(g_palms[k % g_npalms], frnd(0.55f, 0.95f), g_ic, x, z, h, frnd(0, 6.28f), 1.0f, 1);
        placed++;
    }
    { /* 21-12: classic LEGO bushes (in the style of piece 6064; our own low-poly: 3 crossed planes of green spikes) all over
       * the grass, thicker round the islanders' camp. Their own hash (no rnd(): the rest of the island stays); baked together per
       * 240-unit cell - one draw call a cell, no collision */
#if defined(__3DS__) && !defined(BRW_N3DS)
        enum { NB = 480, CELL = 240 }; /* (the 3DS arena: 700 took ~640 KB) */
#else
        enum { NB = 1200, CELL = 240 }; /* (21-12: twice as big and more on the open grass) */
#endif
        static f32 bx[NB], bz[NB], bh[NB], bs[NB], br[NB];
        int nb = 0;
        u32 hs = 0x6064u;
#define BRND() (hs ^= hs << 13, hs ^= hs >> 17, hs ^= hs << 5, (f32)(hs & 0xffffff) / 16777216.0f)
        const f32 cx = -1656.0f - g_ic.x, cz = 124.0f - g_ic.z; /* (the islanders' camp) */
        for (int k = 0; k < 16000 && nb < NB; k++) {
            f32 x, z;
            if (k % 4 == 0) { /* every 4th try: round the camp */
                f32 an = BRND() * 6.2831853f, r = 30.0f + BRND() * 60.0f;
                x = cx + cosf(an) * r, z = cz + sinf(an) * r;
            } else if (k % 4 == 1 && nb > 0) { /* every 4th: by the last one - small groups out on the open grass */
                f32 an = BRND() * 6.2831853f, r = 7.0f + BRND() * 9.0f;
                x = bx[nb - 1] + cosf(an) * r, z = bz[nb - 1] + sinf(an) * r;
            } else {
                x = -ISL_HALF + 15 + BRND() * (2 * ISL_HALF - 75), z = -ISL_HALF + 15 + BRND() * (2 * ISL_HALF - 30);
            }
            f32 sc = 0.8f + BRND() * 0.6f, rot = BRND() * 6.2831853f, h = isl_h(x, z);
            if (h < 1.0f || h > 45.0f || road_dist(x, z) < ROAD_HW + 5 || !site_free(sites, ns, x, z, 4)) continue;
            if (in_park(x, z, 3.0f)) continue;
            if (x + g_ic.x > PK_X0 - 4 && x + g_ic.x < PK_X1 + 4 && z + g_ic.z > PK_Z0 - 4 && z + g_ic.z < PK_Z1 + 4) continue; /* (the car park house's floor) */
            if ((x / KS - VOL_X) * (x / KS - VOL_X) + (z / KS - VOL_Z) * (z / KS - VOL_Z) < 110.0f * 110.0f) continue;
            Vec3 nn = v3(isl_h(x - 2, z) - isl_h(x + 2, z), 4.0f, isl_h(x, z - 2) - isl_h(x, z + 2));
            if (v3_norm(nn).y < 0.85f || bch_t(x, z) > -1.0f) continue; /* (none on the beach) */
            if (cem_in(x + g_ic.x, z + g_ic.z, 3.0f) || bpath_dist(x + g_ic.x, z + g_ic.z) < 6.0f) continue;
            bx[nb] = x, bz[nb] = z, bh[nb] = h, bs[nb] = sc, br[nb] = rot, nb++;
        }
#undef BRND
        int cells = 0;
        for (int gx = -ISL_HALF; gx < ISL_HALF; gx += CELL)
            for (int gz = -ISL_HALF; gz < ISL_HALF; gz += CELL) {
                int any = 0;
                for (int i = 0; i < nb && !any; i++) any = bx[i] >= gx && bx[i] < gx + CELL && bz[i] >= gz && bz[i] < gz + CELL;
                if (!any) continue;
                MeshBuilder mb;
                f32 ox = gx + CELL * 0.5f, oz = gz + CELL * 0.5f;
                /* 21-12 (the unit tests): a bush is 180 vertices before merging - the builder holds 364; the camp's cell had more and
                 * ~14000 faces were dropped (PC/Wii: over 1100 bushes missing). A full builder now makes the cell's next model */
                for (int next = 0; next < nb;) {
                if (!mb_begin(&mb, g_a, CELL * 0.5f + 60.0f)) break;
                f32 lo = 1e9f, hi = -1e9f;
                int i = next;
                for (; i < nb; i++) {
                    if (!(bx[i] >= gx && bx[i] < gx + CELL && bz[i] >= gz && bz[i] < gz + CELL)) continue;
                    if (mb.nv + 3 * 8 > mb.maxv) break; /* (full: the rest in the next model) */
                    f32 R = 3.0f * bs[i]; /* (21-12: twice the size) */
                    lo = MIN(lo, bh[i]), hi = MAX(hi, bh[i]);
                    static const u32 green[4] = {0x3E7A34, 0x4A8038, 0x35703A, 0x5A8236};
                    const u32 g = green[i & 3];
                    mb_texture(&mb, art_tex(ART_BUSH));
                    for (int pl = 0; pl < 3; pl++) { /* the cards, 60 degrees apart */
                        f32 a = br[i] + (f32)pl * 1.0471976f;
                        leaf_card(&mb, v3(bx[i] - ox, bh[i] - 0.25f, bz[i] - oz), v3(cosf(a) * R, 0, sinf(a) * R), v3(0, R * 1.1f, 0), rgb_k(g, 0.55f), rgb_k(g, 1.1f));
                    }
                }
                next = i;
                Model *m = mb_finish(&mb, "bushes");
                if (!m) break;
                Vec3 o = v3(g_ic.x + ox, 0, g_ic.z + oz);
                add_inst(m, m4_translate(o), v3(o.x, (lo + hi) * 0.5f, o.z), CELL * 0.72f + (hi - lo) * 0.5f);
                }
                cells++;
            }
        if (plat_getenv("BRW_SITES")) LOG("bushes: %d in %d cells", nb, cells);
    }
    /* street lamps along the pavements (every ~48 units, alternating sides) */
    for (int s = 6, k = 0; s < g_npath; s += 12, k++) {
        if (g_path[s].tunnel || g_path[s].board || g_w->nlamps >= 700) continue;
        int n2 = MIN(s + 1, g_npath - 1), p2 = MAX(s - 1, 0);
        f32 dx = g_path[n2].x - g_path[p2].x, dz = g_path[n2].z - g_path[p2].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
        f32 side = (k & 1) ? 1.0f : -1.0f, off = ROAD_LANE + ROAD_WALK - 1.0f;
        f32 x = g_path[s].x - dz / dl * side * off, z = g_path[s].z + dx / dl * side * off;
        if (other_road(x, z, s, ROAD_LANE)) continue;
        if ((x - g_ramp_lx) * (x - g_ramp_lx) + (z - g_ramp_lz) * (z - g_ramp_lz) < 46.0f * 46.0f) continue; /* 19-12 (3): not in
                                                                                                    * front of the jump ramp's foot */
        { /* not at the space base ramp: its cutting starts where the side road ends (a lamp hung in the air there) */
            int ix = (int)((x + ISL_HALF) / ISL_CELL + 0.5f), iz = (int)((z + ISL_HALF) / ISL_CELL + 0.5f), near = 0;
            for (int dz2 = -4; dz2 <= 4; dz2++)
                for (int dx2 = -4; dx2 <= 4; dx2++)
                    if (ix + dx2 >= 0 && ix + dx2 < ISL_N && iz + dz2 >= 0 && iz + dz2 < ISL_N) near |= g_ugm[hf_index(ix + dx2, iz + dz2)];
            if (near) continue;
        }
        f32 by = g_by;
        g_by = g_path[s].h + 0.45f + CURB_H;
        town_lamp(v3(g_ic.x, 0, g_ic.z), x, z);
        g_by = by;
    }
    /* Jolly Rogers along the town streets and on the beaches */
    static f32 fpos[32][2];
    for (int k = 0, placed = 0; k < 600 && placed < 22; k++) {
        int s = (int)(rnd() % (u32)g_npath);
        if (g_path[s].tunnel || g_path[s].board) continue;
        int n2 = MIN(s + 1, g_npath - 1), p2 = MAX(s - 1, 0);
        f32 dx = g_path[n2].x - g_path[p2].x, dz = g_path[n2].z - g_path[p2].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
        f32 side = (rnd() & 1) ? 1.0f : -1.0f, off = ROAD_HW + 2.0f;
        f32 x = g_path[s].x - dz / dl * side * off, z = g_path[s].z + dx / dl * side * off, h = isl_h(x, z);
        f32 town = (x / KS + 230) * (x / KS + 230) + (z / KS - 60) * (z / KS - 60);
        if (town > 200.0f * 200.0f && (rnd() & 3)) continue; /* mostly in the harbour town */
        if (h < 0.8f || fabsf(h - g_path[s].h) > 2.5f || road_dist(x, z) < ROAD_HW + 1.0f || !site_free(sites, ns, x, z, 1)) continue;
        int close = 0;
        for (int q = 0; q < placed; q++)
            close |= (fpos[q][0] - x) * (fpos[q][0] - x) + (fpos[q][1] - z) * (fpos[q][1] - z) < 45.0f * 45.0f;
        if (close) continue; /* spread them out */
        fpos[placed][0] = x;
        fpos[placed][1] = z;
        f32 fsc = frnd(0.9f, 1.3f);
        f32 fdx = g_ic.x + x - g_fort_c.x, fdz = g_ic.z + z - g_fort_c.z;
        if (!g_has_fort_c || fdx * fdx + fdz * fdz > 125.0f * 125.0f) { /* 21-12: none by the admirals' fort - its own flags */
            brk_begin();
            place_pirate_flag(x, z, h, atan2f(dx, dz) + 1.5707963f, fsc);
            brk_end(1.5f);
        }
        placed++;
    }
    /* clutter: crates, barrels, carts, chests and torches beside the pavements and the houses */
    #define ON_WALK(px_, pz_) near_walk_lane(g_ic.x + (px_), g_ic.z + (pz_), 3.5f) /* (16-12: activists got stuck on crates standing on a house's footpath) */
    for (int s = 0, placed = 0; s < g_npath && placed < 170; s += 5) {
        if (g_path[s].tunnel || g_path[s].board || (rnd() % 3)) continue;
        int n2 = MIN(s + 1, g_npath - 1), p2 = MAX(s - 1, 0);
        f32 dx = g_path[n2].x - g_path[p2].x, dz = g_path[n2].z - g_path[p2].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
        f32 side = (rnd() & 1) ? 1.0f : -1.0f, off = ROAD_HW + frnd(3.0f, 6.0f);
        f32 x = g_path[s].x - dz / dl * side * off, z = g_path[s].z + dx / dl * side * off, h = isl_h(x, z);
        if (h < 0.8f || fabsf(h - g_path[s].h) > 2.5f || road_dist(x, z) < ROAD_HW + 2.5f || !site_free(sites, ns, x, z, 2)) continue;
        int skip = ON_WALK(x, z); /* (on a footpath: nothing placed, but the same rnd() drawn - the rest of the island stays as it was) */
        int kind = (int)(rnd() % 100);
        if (kind >= 88) { /* a flame brick or a flag pole from the car builder */
            if (!skip) brick_prop(kind < 95 ? BP_FLAME : BP_FLAG, v3(g_ic.x + x, h, g_ic.z + z), atan2f(dx, dz) + side * 1.5707963f);
            else if (kind >= 95) (void)rnd(); /* (brick_prop's flag colour) */
            placed++;
            continue;
        }
        kind = kind < 35 ? 0 : kind < 55 ? 1 : kind < 68 ? 2 : kind < 80 ? 3 : kind < 88 ? 4 : 5;
        if (!g_clutter[kind]) continue;
        f32 yaw = atan2f(dx, dz) + (rnd() & 1) * 1.5707963f;
        if (!skip) {
            brk_begin();
            place_model(g_clutter[kind], g_clutter_sc[kind], g_ic, x, z, h, yaw, 1.0f, kind != 5);
            g_brk_kind = kind == 0 ? 1 : (kind == 1 || kind == 2) ? 2 : 0;
            brk_end(2.5f);
        }
        if (kind <= 2 && (rnd() & 1)) { /* a second barrel / crate next to it */
            int k2 = (int)(rnd() % 3);
            f32 x2 = x + dx / dl * 3.5f, z2 = z + dz / dl * 3.5f;
            if (road_dist(x2, z2) > ROAD_HW + 2.5f && g_clutter[k2]) {
                f32 y2 = frnd(0, 6.28f);
                if (!skip && !ON_WALK(x2, z2)) {
                    brk_begin();
                    place_model(g_clutter[k2], g_clutter_sc[k2], g_ic, x2, z2, isl_h(x2, z2), y2, 1.0f, 1);
                    g_brk_kind = k2 == 0 ? 1 : 2;
                    brk_end(2.5f);
                }
            }
        }
        placed++;
    }
    for (int i = 0; i < ns; i++) { /* a garden fence behind the town houses (the side away from the road) */
        if (sites[i].kind != 2 || (rnd() % 3) == 0) continue;
        f32 r = sites[i].hx + 5.0f, best = -1;
        int q = 0;
        for (int k = 0; k < 4; k++) {
            f32 fx = k == 1 ? -1.0f : k == 3 ? 1.0f : 0.0f, fz = k == 0 ? -1.0f : k == 2 ? 1.0f : 0.0f;
            f32 d = road_dist(sites[i].x + fx * r, sites[i].z + fz * r);
            if (d > best) { best = d; q = k; }
        }
        f32 fx = q == 1 ? -1.0f : q == 3 ? 1.0f : 0.0f, fz = q == 0 ? -1.0f : q == 2 ? 1.0f : 0.0f;
        f32 cx = sites[i].x + fx * r, cz = sites[i].z + fz * r, ax = cx - fz * r, az = cz + fx * r, bx = cx + fz * r, bz = cz - fx * r;
        f32 ha = isl_h(ax, az), hb = isl_h(bx, bz);
        if (fabsf(ha - hb) > 1.5f || ha < 0.8f) continue;
        fence_line(v3(g_ic.x + ax, MIN(ha, hb) - 0.1f, g_ic.z + az), v3(g_ic.x + bx, MIN(ha, hb) - 0.1f, g_ic.z + bz), 0);
    }
    for (int s = 30, placed = 0; s < g_npath && placed < 22; s += 37) { /* high plank fences along the roads in the countryside */
        if (g_path[s].tunnel || g_path[s].board) continue;
        int n2 = MIN(s + 1, g_npath - 1), p2 = MAX(s - 1, 0);
        f32 dx = g_path[n2].x - g_path[p2].x, dz = g_path[n2].z - g_path[p2].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
        dx /= dl; dz /= dl;
        f32 side = (s & 1) ? 1.0f : -1.0f, off = ROAD_HW + 4.0f;
        f32 x = g_path[s].x - dz * side * off, z = g_path[s].z + dx * side * off;
        f32 x1 = x + dx * 30.0f, z1 = z + dz * 30.0f, h0 = isl_h(x, z), h1 = isl_h(x1, z1);
        if (fabsf(h0 - h1) > 1.2f || h0 < 1.0f || road_dist(x, z) < ROAD_HW + 2.5f || road_dist(x1, z1) < ROAD_HW + 2.5f ||
            !site_free(sites, ns, x, z, 4) || !site_free(sites, ns, x1, z1, 4)) continue;
        fence_line(v3(g_ic.x + x, MIN(h0, h1) - 0.1f, g_ic.z + z), v3(g_ic.x + x1, MIN(h0, h1) - 0.1f, g_ic.z + z1), 1);
        placed++;
    }
    for (int i = 0; i < ns; i++) { /* stacked goods beside the town houses and shops */
        if ((sites[i].kind != 2 && sites[i].kind != 10 && sites[i].kind != 1) || (rnd() & 1)) continue;
        for (int t = 0; t < 3; t++) {
            f32 a = frnd(0, 6.28f), r = sites[i].hx + 3.0f;
            f32 x = sites[i].x + cosf(a) * r, z = sites[i].z + sinf(a) * r;
            if (road_dist(x, z) < ROAD_HW + 2.5f) continue;
            int kind = (int)(rnd() % 3);
            if (g_clutter[kind]) {
                f32 yaw = frnd(0, 6.28f);
                if (!ON_WALK(x, z)) { /* (the same rnd() drawn either way) */
                    brk_begin();
                    place_model(g_clutter[kind], g_clutter_sc[kind], g_ic, x, z, isl_h(x, z), yaw, 1.0f, 1);
                    g_brk_kind = kind == 0 ? 1 : 2;
                    brk_end(2.5f);
                }
            }
        }
    }
    for (int k = 0, placed = 0; k < 400 && placed < 7; k++) { /* lookouts and skull towers */
        f32 x = frnd(-ISL_HALF + 40, ISL_HALF - 120), z = frnd(-ISL_HALF + 40, ISL_HALF - 40), h = isl_h(x, z);
        int skull = placed & 1;
        if (skull ? (h < 1.0f || h > 5.0f) : h < 28.0f) continue; /* skull towers on beaches, lookouts high up */
        if (road_dist(x, z) < ROAD_HW + 14 || !site_free(sites, ns, x, z, 10) || in_park(x, z, 12.0f)) continue;
        if ((x / KS - VOL_X) * (x / KS - VOL_X) + (z / KS - VOL_Z) * (z / KS - VOL_Z) < 125.0f * 125.0f) continue;
        g_by = h;
        prop(v3(g_ic.x, 0, g_ic.z), skull ? 2 : 3, x, z);
        sites[ns++] = (Site){x, z, 10, 10, 8};
        placed++;
    }
    for (int i = 0; i < ns; i++) /* barrels and boxes at the hideouts */
        if (sites[i].kind == 3 && !(fabsf(sites[i].x - g_crush_lx) < 1.0f && fabsf(sites[i].z - g_crush_lz) < 1.0f)) { /* (not the crusher's) */
            g_by = isl_h(sites[i].x + 16, sites[i].z);
            prop(v3(g_ic.x, 0, g_ic.z), 0, sites[i].x + 16, sites[i].z);
            g_by = isl_h(sites[i].x + 14, sites[i].z + 8);
            prop(v3(g_ic.x, 0, g_ic.z), 1, sites[i].x + 14, sites[i].z + 8);
        }
    for (int k = 0, placed = 0; k < 600 && placed < 8; k++) { /* coastal cannons facing the sea */
        f32 a = frnd(0, 6.2831853f), r = ISL_HALF * 0.7f;
        f32 x = cosf(a) * r, z = sinf(a) * r;
        for (int st = 0; st < 40 && isl_h(x, z) < 3.0f; st++) { x *= 0.97f; z *= 0.97f; } /* step inland */
        f32 h = isl_h(x, z);
        if (h < 3.0f || h > 20.0f || road_dist(x, z) < ROAD_HW + 6 || x > ISL_HALF - 120) continue;
        MeshBuilder mb;
        mb_begin(&mb, g_a, 26.0f); /* (built at its height h <= 20: extent 12 wrapped the s16 positions) */
        int along_x = fabsf(x) > fabsf(z);
        g_by = h;
        cannon(&mb, 0, 0, h, along_x);
        Model *m = mb_finish(&mb, "cannon");
        Vec3 p = v3(g_ic.x + x, 0, g_ic.z + z);
        f32 sx = (along_x && x < 0) ? -1.0f : 1.0f, sz = (!along_x && z < 0) ? -1.0f : 1.0f;
        Mat4 xf = m4_identity();
        xf.m[0] = sx; xf.m[10] = sz; xf.m[12] = p.x; xf.m[14] = p.z; /* point the barrel out to sea */
        if (m) add_inst(m, xf, v3(p.x, h, p.z), 6.0f);
        placed++;
    }
    g_by = CURB;
    g_bch_old = 0;
    island_harbour();
    cave_build();
    rowboats();
    for (int k = 0; k < 12; k++) { /* test points spread along the roads */
        int s = k * g_npath / 12, s2 = (s + 2) % g_npath;
        g_w->test_pts[k] = v3(c.x + g_path[s].x, g_path[s].h, c.z + g_path[s].z);
        g_w->test_dirs[k] = v3_norm(v3(g_path[s2].x - g_path[s].x, 0, g_path[s2].z - g_path[s].z));
    }
    g_w->ntest = 12;
    int nboard = 0;
    for (int s = 0; s < g_npath; s++) nboard += g_path[s].board;
    for (int s = 0; s < g_npath; s++) /* test point 1: just before the first bridge */
        if (g_path[s].board) {
            int s0 = (s - 12 + g_npath) % g_npath, s2 = (s0 + 2) % g_npath;
            g_w->test_pts[1] = v3(c.x + g_path[s0].x, g_path[s0].h, c.z + g_path[s0].z);
            g_w->test_dirs[1] = v3_norm(v3(g_path[s2].x - g_path[s0].x, 0, g_path[s2].z - g_path[s0].z));
            break;
        }
    LOG("island: %d bridge samples", nboard);
    { /* pedestrian lanes along the pavements (both sides of every road), every 2nd sample */
        int maxw = MAX_WALK, nw = g_w->nwalk;
        for (int pid = 0; g_w->walk && g_w->walk_brk && pid < g_npaths; pid++)
            for (int sd = -1; sd <= 1; sd += 2) {
                int f0 = g_pfirst[pid], cnt = g_pcount[pid];
                for (int k = 0; k < cnt && nw < maxw; k += 2) {
                    int i = f0 + k, j = f0 + MIN(k + 1, cnt - 1), h = f0 + MAX(k - 1, 0);
                    f32 dx = g_path[j].x - g_path[h].x, dz = g_path[j].z - g_path[h].z, dl = sqrtf(dx * dx + dz * dz) + 1e-4f;
                    f32 off = sd * (ROAD_LANE + ROAD_WALK * 0.5f);
                    f32 px = g_path[i].x - dz / dl * off, pz = g_path[i].z + dx / dl * off;
                    int bad = g_path[i].board || other_road(px, pz, i, ROAD_LANE + 2.0f); /* tunnels too: people walk through */
                    if (bad) {
                        if (nw) g_w->walk_brk[nw - 1] = 1;
                        continue;
                    }
                    g_w->walk[nw] = v3(c.x + px, g_path[i].h + 0.45f + CURB_H, c.z + pz);
                    g_w->walk_brk[nw] = 0;
                    nw++;
                }
                if (nw) g_w->walk_brk[nw - 1] = 1; /* end of this lane */
            }
        g_w->nwalk = nw;
    }
    /* footpaths joining the market, the gang bases and the pirate nests to the pavements, so people
     * can walk between them (peds step from one lane to another where two lanes meet) */
    for (int i = 0; i < ns && g_w->walk; i++) {
        int k = sites[i].kind;
        if (k != 4 && k != 0 && k != 11 && k != 9) continue;
        f32 sx = sites[i].x, sz = sites[i].z, r = sites[i].hx;
        int best = -1;
        f32 bd = 1e30f;
        for (int j = 0; j < g_w->nwalk; j++) { /* nearest pavement point outside the site */
            f32 dx = g_w->walk[j].x - (c.x + sx), dz = g_w->walk[j].z - (c.z + sz), d = dx * dx + dz * dz;
            if (d > (r + 6) * (r + 6) && d < bd && fabsf(g_w->walk[j].x - c.x) < ISL_HALF && fabsf(g_w->walk[j].z - c.z) < ISL_HALF) {
                bd = d;
                best = j;
            }
        }
        if (best < 0 || bd > 200.0f * 200.0f) continue;
        Vec3 to = g_w->walk[best];
        f32 dx = to.x - (c.x + sx), dz = to.z - (c.z + sz);
        if (k == 0) { /* the fort: go out through the gate on that side */
            if (fabsf(dx) > fabsf(dz)) dz = 0; else dx = 0;
        }
        f32 dl = sqrtf(dx * dx + dz * dz) + 1e-3f;
        f32 x0 = sx + dx / dl * (k == 0 ? 20.0f : r * 0.6f), z0 = sz + dz / dl * (k == 0 ? 20.0f : r * 0.6f);
        f32 x1 = to.x - c.x, z1 = to.z - c.z, len = sqrtf((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
        int steps = (int)(len / 5.0f) + 1;
        if (g_w->nwalk + steps + 2 >= MAX_WALK) break;
        for (int t = 0; t <= steps; t++) {
            f32 f = (f32)t / steps, x = x0 + (x1 - x0) * f, z = z0 + (z1 - z0) * f;
            g_w->walk[g_w->nwalk] = v3(c.x + x, MAX(isl_h(x, z), 0.8f) + 0.3f, c.z + z);
            g_w->walk_brk[g_w->nwalk++] = 0;
        }
        g_w->walk_brk[g_w->nwalk - 1] = 1;
    }
    if (g_w->walk && g_w->nwalk + 260 < MAX_WALK) { /* an invisible footpath up the volcano (zigzag up the south face, away from the
                                                     * lava stream) and round the crater's rim - people walk up there */
        f32 vx = VOL_X * KS, vz = VOL_Z * KS, R = VOL_R * KS;
        Vec3 foot = v3(c.x + vx, 0, c.z + vz - 0.95f * R);
        int best = -1;
        f32 bd = 1e30f;
        for (int j = 0; j < g_w->nwalk; j++) {
            f32 dx = g_w->walk[j].x - foot.x, dz = g_w->walk[j].z - foot.z, d = dx * dx + dz * dz;
            if (d < bd) { bd = d; best = j; }
        }
        /* legs of the zigzag: (angle round the volcano, distance / R); -pi/2 = south */
        static const f32 zz[][2] = {{-1.57f, 0.92f}, {-2.25f, 0.78f}, {-0.95f, 0.64f}, {-2.15f, 0.5f}, {-1.05f, 0.4f}, {-1.6f, 0.29f}};
        const int NZ = (int)(sizeof zz / sizeof zz[0]);
        Vec3 prev = best >= 0 && bd < 120.0f * 120.0f ? g_w->walk[best] : v3(0, -1000, 0);
        for (int k = 0; k < NZ; k++) {
            f32 x1 = vx + cosf(zz[k][0]) * zz[k][1] * R, z1 = vz + sinf(zz[k][0]) * zz[k][1] * R;
            if (prev.y < -999.0f) { prev = v3(c.x + x1, isl_h(x1, z1) + 0.3f, c.z + z1); continue; }
            f32 x0 = prev.x - c.x, z0 = prev.z - c.z, len = sqrtf((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
            int steps = (int)(len / 5.0f) + 1;
            for (int t = 0; t < steps; t++) {
                f32 f = (f32)t / steps, x = x0 + (x1 - x0) * f, z = z0 + (z1 - z0) * f;
                g_w->walk[g_w->nwalk] = v3(c.x + x, isl_h(x, z) + 0.3f, c.z + z);
                g_w->walk_brk[g_w->nwalk++] = 0;
            }
            prev = v3(c.x + x1, isl_h(x1, z1) + 0.3f, c.z + z1);
        }
        g_w->walk[g_w->nwalk] = prev;
        g_w->walk_brk[g_w->nwalk++] = 1; /* (the end of the way up: it meets the ring here) */
        for (int t = 0; t <= 48; t++) { /* the ring round the crater (starts and ends where the way up arrives) */
            f32 an = -1.6f + 6.2831853f * t / 48, x = vx + cosf(an) * 0.29f * R, z = vz + sinf(an) * 0.29f * R;
            g_w->walk[g_w->nwalk] = v3(c.x + x, isl_h(x, z) + 0.3f, c.z + z);
            g_w->walk_brk[g_w->nwalk++] = t == 48;
        }
        if (plat_getenv("BRW_SITES")) LOG("volcano path from walk %d (%.0f away), %d points", best, sqrtf(bd), g_w->nwalk);
    }
    for (int p = 0; p < 3 && g_w->walk; p++) { /* pavement -> along the pier -> up the gangway -> round the deck and back */
        if (!g_pier[p].ok || g_w->nwalk + 80 >= MAX_WALK) continue;
        Vec3 o = g_pier[p].o;
        f32 gx = g_pier[p].gx, sd = g_pier[p].sd, dk = g_pier[p].deck + 0.3f, cz = sd * SHIP_Z, L = g_pier[p].len;
        Vec3 land = v3_add(o, v3(L + 10, 0, 0));
        land.y = isl_h(land.x - c.x, land.z - c.z) + 0.3f;
        int best = -1;
        f32 bd = 1e30f;
        for (int j = 0; j < g_w->nwalk; j++) {
            f32 dx = g_w->walk[j].x - land.x, dz = g_w->walk[j].z - land.z, d = dx * dx + dz * dz;
            if (d < bd) { bd = d; best = j; }
        }
        Vec3 pts[10];
        int np = 0;
        if (best >= 0 && bd < 160.0f * 160.0f) pts[np++] = g_w->walk[best];
        pts[np++] = land;
        pts[np++] = v3_add(o, v3(gx, 2.3f, 0));
        pts[np++] = v3_add(o, v3(gx, 2.3f, sd * 6.0f));
        pts[np++] = v3_add(o, v3(gx, dk, sd * 21.5f));
        pts[np++] = v3_add(o, v3(gx + 14, dk, cz - sd * 5));
        pts[np++] = v3_add(o, v3(gx - 27, dk, cz - sd * 5));
        pts[np++] = v3_add(o, v3(gx - 27, dk, cz + sd * 5));
        pts[np++] = v3_add(o, v3(gx + 14, dk, cz + sd * 5));
        pts[np++] = v3_add(o, v3(gx + 14, dk, cz - sd * 5));
        for (int k = 0; k + 1 < np; k++) {
            Vec3 a = pts[k], b = pts[k + 1];
            int steps = (int)(v3_len(v3_sub(b, a)) / 4.0f) + 1;
            for (int t = (k == 0 ? 0 : 1); t <= steps; t++) {
                Vec3 q = v3_lerp(a, b, (f32)t / steps);
                if (k == 0) q.y = MAX(isl_h(q.x - c.x, q.z - c.z), 0.8f) + 0.3f; /* over land to the pier */
                g_w->walk[g_w->nwalk] = q;
                g_w->walk_brk[g_w->nwalk++] = 0;
            }
        }
        g_w->walk_brk[g_w->nwalk - 1] = 1;
    }
    for (int k = 0; k < g_ntrail && g_w->walk && g_w->nwalk + 2 < MAX_WALK; k++) { /* the countryside footpaths */
        if (g_trail[k].y < -999.0f) {
            if (g_w->nwalk) g_w->walk_brk[g_w->nwalk - 1] = 1;
            continue;
        }
        g_w->walk[g_w->nwalk] = v3(c.x + g_trail[k].x, isl_h(g_trail[k].x, g_trail[k].z) + 0.3f, c.z + g_trail[k].z);
        g_w->walk_brk[g_w->nwalk++] = 0;
    }
    if (g_w->nwalk) g_w->walk_brk[g_w->nwalk - 1] = 1;
    coast_links(); /* 16-12: the footpaths that ended near the water joined to the promenade */
    if (plat_getenv("BRW_SITES")) /* test: the lane ends here that meet no other lane (peds.c advance: 7) */
        for (int i = 0, a = 0; i < g_w->nwalk; i++) {
            if (!g_w->walk_brk[i]) continue;
            for (int e = 0; e < 2; e++) {
                Vec3 q = g_w->walk[e ? i : a];
                f32 best = 1e9f;
                for (int k = 0; k < g_w->nwalk; k++) if ((k < a || k > i) && fabsf(g_w->walk[k].y - q.y) < 3.0f) best = MIN(best, v3_dist_xz(g_w->walk[k], q));
                if (i - a > 3 && best > 7.0f && q.y < 300.0f && q.y > -12.0f) LOG("lane end %.0f %.0f: %.1f to the next lane (%d points)", q.x, q.z, best, i - a + 1);
            }
            a = i + 1;
        }
    bch_lane();
    bch_life(sites, ns);
    free(g_hold), g_hold = NULL;
    dun_build(); /* 16-12: the dungeon under the grass (gen/dungeon.c) */
    mine_build(); /* 21-12: the mine's way in behind the knights' castle (gen/mine.c) */
    if (g_w->ug_r > 0 && g_w->walk && g_w->nwalk + 100 < MAX_WALK) { /* round 58: the space base's pavement inside the round road
        * (spacebase.c) - a ring lane; peds.c lets only space people walk down here (y < UG_PED_Y) */
        f32 r = g_w->ug_road_r - 10.0f - UG_WALK_W * 0.5f;
        for (int k = 0; k <= 80; k++) {
            f32 a = 6.2831853f * k / 80;
            g_w->walk[g_w->nwalk] = v3(g_w->ug_c.x + cosf(a) * r, g_w->ug_c.y + 0.6f, g_w->ug_c.z + sinf(a) * r);
            g_w->walk_brk[g_w->nwalk++] = 0;
        }
        g_w->walk_brk[g_w->nwalk - 1] = 1;
    }
    ice_walks(); /* round 55b: the Ice Planet's pavements */
    g_w->lane = (Vec3 *)arena_alloc(g_a, sizeof(Vec3) * (g_npath + UG_LANE_MAX + PK_LANE_MAX + SKY_LANE_MAX + (g_w->ip_road ? g_w->nip_road * 3 + 8 : 0)), 4); /* every road for traffic (the ring first) + the space base's + the Ice Planet's */
    g_w->ntj = 0;
    if (g_w->lane) {
        for (int s = 0; s < g_npath; s++) g_w->lane[s] = v3(c.x + g_path[s].x, g_path[s].h, c.z + g_path[s].z);
        g_w->nlane = g_npath;
        g_w->nlroad = g_npaths;
        for (int p = 0; p < g_npaths; p++) {
            __typeof__(g_w->lroad[0]) *r = &g_w->lroad[p];
            r->first = g_pfirst[p], r->n = g_pcount[p], r->loop = p == 0;
            for (int e = 0; e < 2; e++) {
                r->end_road[e] = -1, r->end_s[e] = 0;
                if (r->loop || r->n < 2 || (p == g_paint_road && e == 1)) continue; /* (the paint shop's spur ends at the garage) */
                int end = e ? r->first + r->n - 1 : r->first, best = -1;
                f32 bd = (ROAD_HW * 2.5f) * (ROAD_HW * 2.5f);
                for (int i = 0; i < g_npath; i++) { /* the road it runs into (a junction), else a dead end */
                    if (g_path[i].pid == p) continue;
                    f32 dx = g_path[i].x - g_path[end].x, dz = g_path[i].z - g_path[end].z;
                    if (dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = i;
                }
                if (best < 0) continue;
                r->end_road[e] = g_path[best].pid, r->end_s[e] = best - g_pfirst[g_path[best].pid];
                if (g_w->ntj < (int)(sizeof g_w->tj / sizeof g_w->tj[0])) {
                    __typeof__(g_w->tj[0]) *j = &g_w->tj[g_w->ntj++];
                    j->main = (short)g_path[best].pid, j->s = (short)r->end_s[e], j->side = (short)p, j->end = (short)e;
                }
            }
            if (plat_getenv("BRW_LOGRING") && p == 0) for (int k = 0; k < r->n; k += 8) LOG("ring %d: %.0f %.1f %.0f", k, g_w->lane[r->first + k].x, g_w->lane[r->first + k].y, g_w->lane[r->first + k].z);
            if (plat_getenv("BRW_SITES")) LOG("traffic road %d: %d samples, loop %d, ends -> %d/%d (%.0f,%.0f .. %.0f,%.0f)", p, r->n, r->loop, r->end_road[0], r->end_road[1], g_w->lane[r->first].x, g_w->lane[r->first].z, g_w->lane[r->first + r->n - 1].x, g_w->lane[r->first + r->n - 1].z);
        }
    }
    if (g_w->lane && g_ug_end >= 0 && g_w->ug_r > 0 && g_w->nlroad < 16) { /* round 44: traffic drives down to the space base */
        /* one more road: from the end of the space base's drive straight down the ramp, on into the cavern to its round road,
         * once round it - the end is a dead end (a U-turn: back round and up again). The drive's end leads onto it. */
        f32 ex, ez, h0, dx, dz, len;
        ug_ramp(&ex, &ez, &h0, &dx, &dz, &len);
        int first = g_w->nlane, n = 0;
        Vec3 *L = g_w->lane + first;
        for (f32 a = 4.0f; a <= len && n < UG_LANE_MAX; a += 4.0f) /* the ramp */
            L[n++] = v3(c.x + ex + dx * a, ug_floor(h0, a / len), c.z + ez + dz * a);
        Vec3 C = g_w->ug_c;
        f32 rr = g_w->ug_road_r, a0 = atan2f(L[n - 1].z - C.z, L[n - 1].x - C.x);
        for (f32 r = g_w->ug_r - 2.0f - 4.0f; r > rr && n < UG_LANE_MAX; r -= 4.0f) /* on to the round road */
            L[n++] = v3(C.x + cosf(a0) * r, C.y, C.z + sinf(a0) * r);
        int steps = (int)(6.2831853f * rr / 4.0f);
        for (int k = 0; k <= steps && n < UG_LANE_MAX; k++) { /* once round (the way the angle grows) */
            f32 a = a0 + 6.2831853f * (f32)k / (f32)steps;
            L[n++] = v3(C.x + cosf(a) * rr, C.y, C.z + sinf(a) * rr);
        }
        int drive = g_path[g_ug_end].pid, rn = g_w->nlroad++;
        __typeof__(g_w->lroad[0]) *r = &g_w->lroad[rn], *dr = &g_w->lroad[drive];
        r->first = first, r->n = n, r->loop = 0;
        r->end_road[0] = drive, r->end_s[0] = g_ug_end - g_pfirst[drive];
        r->end_road[1] = -1, r->end_s[1] = 0;
        int e = (g_ug_end - g_pfirst[drive]) > dr->n / 2; /* (which end of the drive the ramp starts at) */
        dr->end_road[e] = rn, dr->end_s[e] = 0;
        g_w->nlane += n;
        if (plat_getenv("BRW_SITES")) LOG("traffic road %d (space base): %d samples from road %d end %d, cavern ring r %.0f", rn, n, drive, e, rr);
    }
    if (g_w->lane && g_npk_lane > 8 && g_w->nlroad < 16) { /* 17-12: the car park's road up to the DJ club - it goes on from
        * the dead-end road that ends at the car park's entrance (that road's end leads onto it; its own far end: a U-turn on the lot) */
        int br = -1, be = 0;
        f32 bd = 14.0f * 14.0f;
        for (int p = 0; p < g_w->nlroad; p++) {
            __typeof__(g_w->lroad[0]) *r = &g_w->lroad[p];
            if (r->loop) continue;
            for (int e = 0; e < 2; e++) {
                Vec3 q = g_w->lane[e ? r->first + r->n - 1 : r->first];
                f32 dx = q.x - g_pk_lane[0].x, dz = q.z - g_pk_lane[0].z;
                if (r->end_road[e] < 0 && dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, br = p, be = e;
            }
        }
        if (br >= 0) {
            int rn = g_w->nlroad++, first = g_w->nlane;
            for (int k = 0; k < g_npk_lane; k++) g_w->lane[first + k] = g_pk_lane[k];
            __typeof__(g_w->lroad[0]) *r = &g_w->lroad[rn], *dr = &g_w->lroad[br];
            r->first = first, r->n = g_npk_lane, r->loop = 0;
            r->end_road[0] = br, r->end_s[0] = be ? dr->n - 1 : 0;
            r->end_road[1] = -1, r->end_s[1] = 0;
            dr->end_road[be] = rn, dr->end_s[be] = 0;
            g_w->nlane += g_npk_lane;
            if (plat_getenv("BRW_SITES")) LOG("traffic road %d (car park + DJ bridge): %d samples from road %d end %d", rn, r->n, br, be);
            if (g_nsky_lane > 8 && g_sky_road >= 0 && g_w->nlroad < 16 && g_w->ntj + 2 <= (int)(sizeof g_w->tj / sizeof g_w->tj[0])) {
                /* 18-12: the sky ramp - from the car park road on the roof (its nearest sample) to the main road at its foot */
                int ps = 0;
                f32 pd = 1e18f;
                for (int k = 0; k < g_npk_lane; k++) {
                    Vec3 d = v3_sub(g_pk_lane[k], g_sky_lane[0]);
                    if (v3_dot(d, d) < pd) pd = v3_dot(d, d), ps = k;
                }
                int sn = g_w->nlroad++, sf = g_w->nlane, mp = g_path[g_sky_road].pid, ms = g_sky_road - g_pfirst[mp];
                for (int k = 0; k < g_nsky_lane; k++) g_w->lane[sf + k] = g_sky_lane[k];
                __typeof__(g_w->lroad[0]) *q = &g_w->lroad[sn];
                q->first = sf, q->n = g_nsky_lane, q->loop = 0;
                q->end_road[0] = rn, q->end_s[0] = ps;
                q->end_road[1] = mp, q->end_s[1] = ms;
                g_w->nlane += g_nsky_lane;
                __typeof__(g_w->tj[0]) *j = &g_w->tj[g_w->ntj++];
                j->main = (short)rn, j->s = (short)ps, j->side = (short)sn, j->end = 0;
                j = &g_w->tj[g_w->ntj++];
                j->main = (short)mp, j->s = (short)ms, j->side = (short)sn, j->end = 1;
                if (plat_getenv("BRW_SITES")) LOG("traffic road %d (sky ramp): %d samples, from road %d at %d (%.1f away) to road %d at %d", sn, g_nsky_lane, rn, ps, sqrtf(pd), mp, ms);
            }
        } else LOG("car park road: no road end at its start");
    }
    g_w->ip_lroad = -1;
    if (g_w->lane && g_w->ip_road && g_w->nip_road > 8 && g_w->nlroad < 16) { /* round 55: the Ice Planet's ring road (a loop of its own) */
        int rn = g_w->nlroad++, first = g_w->nlane, n = 0, N = g_w->nip_road;
        f32 len = 0;
        for (int k = 0; k < N; k++) len += v3_len(v3_sub(g_w->ip_road[(k + 1) % N], g_w->ip_road[k]));
        int want = MIN((int)(len / 4.0f), N * 3); /* (traffic: samples ~4 apart) */
        f32 step = len / (f32)want, at = 0;
        for (int k = 0; k < N && n < want; k++) {
            Vec3 a = g_w->ip_road[k], b = g_w->ip_road[(k + 1) % N];
            f32 sl = v3_len(v3_sub(b, a));
            for (; at < sl && n < want; at += step) g_w->lane[first + n++] = v3_lerp(a, b, at / sl);
            at -= sl;
        }
        __typeof__(g_w->lroad[0]) *r = &g_w->lroad[rn];
        r->first = first, r->n = n, r->loop = 1;
        r->end_road[0] = r->end_road[1] = -1, r->end_s[0] = r->end_s[1] = 0;
        g_w->nlane += n;
        g_w->ip_lroad = rn;
        if (plat_getenv("BRW_SITES")) LOG("traffic road %d (ice planet): %d samples", rn, r->n);
    }
    paint_sign_gen(); /* 18-12: the painted sign over the street (after the roads: it stands over one) */
    sky_walkers(); /* 18-12 v3: nobody walks inside the sky ramp */
    if (plat_getenv("BRW_SITES")) sky_check(); /* 18-12: anything in the sky ramp's way? */
    for (int s = 0; s < g_npath; s++) /* test point 0: just before the first tunnel */
        if (g_path[s].tunnel) {
            int s0 = (s - 9 + g_npath) % g_npath, s2 = (s0 + 2) % g_npath;
            g_w->test_pts[0] = v3(c.x + g_path[s0].x, g_path[s0].h, c.z + g_path[s0].z);
            g_w->test_dirs[0] = v3_norm(v3(g_path[s2].x - g_path[s0].x, 0, g_path[s2].z - g_path[s0].z));
            break;
        }
    int ntun = 0;
    for (int s = 0; s < g_npath; s++) ntun += g_path[s].tunnel;
    LOG("island: %d road samples (%d in tunnels), %d buildings, centre %.0f %.0f, volcano %.0f %.0f", g_npath, ntun, ns,
        c.x, c.z, c.x + VOL_X * KS, c.z + VOL_Z * KS);
}



static World *generate(Arena *a, const char *root, const char (*names)[64], int nworlds) {
    g_rng = 20261121u;
    g_ncv = g_nct = 0;
    if (!g_cvh) g_cvh = (u16 *)malloc(sizeof(u16) * CV_HASH);
    if (g_cvh) memset(g_cvh, 0xff, sizeof(u16) * CV_HASH);
    g_cv_shared = 0;
    if (!g_cv) g_cv = (Vec3 *)malloc(sizeof(Vec3) * MAX_CV);
    if (!g_ct) g_ct = (CollTri *)malloc(sizeof(CollTri) * MAX_CT);
    if (!g_cv || !g_ct) { LOG("world: no memory for the collision scratch"); return NULL; }
    g_next_group = 2;
    g_cannon_spot = v3(0, -1000.0f, 0);
    memset(g_pier, 0, sizeof g_pier);
    g_njunc = 0;
    g_a = a;
    g_root = root;
    World *w = (World *)arena_alloc(a, sizeof *w, 8);
    if (!w) return NULL;
    memset(w, 0, sizeof *w);
    g_w = w;
    w->sky_rgb = 0xc4d8e6; /* = ATMOS_HAZE: fog fades into the hazy horizon of the sky dome */
    w->inst = (WorldInst *)arena_alloc(a, sizeof(WorldInst) * MAX_INST, 8);
    w->portals = (Portal *)arena_alloc(a, sizeof(Portal) * 32, 4);
    w->walk = (Vec3 *)arena_alloc(a, sizeof(Vec3) * MAX_WALK, 4);
    w->walk_brk = (u8 *)arena_alloc(a, MAX_WALK, 1);
    { /* the street lamp: a round foot, a slim post with rings, a six-sided lantern (narrow at the bottom) under a pointed hat */
        MeshBuilder lm;
        const u32 IRON = 0x26282A, GLASS = 0xF6E6A0;
        mb_begin(&lm, a, 16.0f);
        turned(&lm, 6, 1.25f, 1.25f, 0, 0.45f, IRON, 1);
        turned(&lm, 6, 0.95f, 0.45f, 0.45f, 1.5f, IRON, 0);
        turned(&lm, 6, 0.30f, 0.22f, 1.5f, 10.6f, IRON, 0);
        turned(&lm, 6, 0.42f, 0.42f, 3.2f, 3.6f, IRON, 1);
        turned(&lm, 6, 0.25f, 0.95f, 10.6f, 11.3f, IRON, 1);
        turned(&lm, 6, 0.72f, 1.10f, 11.3f, 13.4f, GLASS, 0);
        for (int k = 0; k < 6; k++) { /* the bars between the panes */
            f32 a0 = k * 1.0471976f - 0.09f, a1 = a0 + 0.18f;
            mb_quad(&lm, v3(cosf(a0) * 0.78f, 11.3f, sinf(a0) * 0.78f), v3(cosf(a0) * 1.16f, 13.4f, sinf(a0) * 1.16f), v3(cosf(a1) * 1.16f, 13.4f, sinf(a1) * 1.16f), v3(cosf(a1) * 0.78f, 11.3f, sinf(a1) * 0.78f), IRON, 0.9f);
        }
        turned(&lm, 6, 1.45f, 0.30f, 13.4f, 14.4f, IRON, 0);
        turned(&lm, 6, 0.30f, 0.05f, 14.4f, 15.1f, IRON, 0);
        g_lamp = mb_finish(&lm, "street lamp");
    }
    g_pine = make_pine(a);
    { /* street furniture (procedural, LEGO colours) */
        MeshBuilder pm;
        mb_begin(&pm, a, 4.0f); /* fire hydrant: a foot, a round body, a domed cap, a nozzle each side */
        turned(&pm, 8, 0.8f, 0.8f, 0, 0.3f, 0x8C231A, 1);
        turned(&pm, 8, 0.52f, 0.48f, 0.3f, 1.9f, 0xA8261C, 0);
        turned(&pm, 8, 0.66f, 0.66f, 1.9f, 2.1f, 0x8C231A, 1);
        turned(&pm, 8, 0.55f, 0.18f, 2.1f, 2.6f, 0xA8261C, 1);
        turned(&pm, 4, 0.16f, 0.16f, 2.6f, 2.85f, 0xD9A52B, 1);
        beam(&pm, v3(-0.95f, 1.4f, 0), v3(0.95f, 1.4f, 0), 0.24f, 0xD9A52B);
        for (int k = -1; k <= 1; k += 2) mb_box(&pm, v3(k * 0.95f - 0.08f, 1.1f, -0.3f), v3(k * 0.95f + 0.08f, 1.7f, 0.3f), 0x8C8E8C);
        g_sprop[0] = mb_finish(&pm, "hydrant");
        mb_begin(&pm, a, 4.0f); /* green bin: ribs, a rim, a domed lid with a dark slot */
        turned(&pm, 8, 0.95f, 1.12f, 0, 2.5f, 0x2C6238, 0);
        for (int k = 0; k < 8; k++) {
            f32 an = k * 0.7853982f, c = cosf(an), n = sinf(an);
            mb_quad(&pm, v3(c * 0.98f - n * 0.09f, 0.1f, n * 0.98f + c * 0.09f), v3(c * 1.17f - n * 0.09f, 2.4f, n * 1.17f + c * 0.09f), v3(c * 1.17f + n * 0.09f, 2.4f, n * 1.17f - c * 0.09f), v3(c * 0.98f + n * 0.09f, 0.1f, n * 0.98f - c * 0.09f), 0x1E4628, 1.0f);
        }
        turned(&pm, 8, 1.25f, 1.25f, 2.5f, 2.75f, 0x1E4628, 0);
        turned(&pm, 8, 1.25f, 0.5f, 2.75f, 3.25f, 0x2C6238, 1);
        mb_box(&pm, v3(-0.5f, 2.95f, -0.98f), v3(0.5f, 3.2f, -0.6f), 0x1B1B1B);
        g_sprop[1] = mb_finish(&pm, "bin");
        mb_begin(&pm, a, 4.0f); /* red post box: a round-topped box on a post, a slot under a flap, a white label */
        turned(&pm, 6, 0.6f, 0.6f, 0, 0.25f, 0x3A3C3E, 1);
        turned(&pm, 6, 0.2f, 0.2f, 0.25f, 2.2f, 0x3A3C3E, 0);
        mb_box(&pm, v3(-0.8f, 2.2f, -0.6f), v3(0.8f, 3.7f, 0.6f), 0xA8261C);
        for (int k = 0; k < 4; k++) { /* the round top */
            f32 a0 = k * 0.7853982f, a1 = a0 + 0.7853982f;
            mb_quad(&pm, v3(-0.8f, 3.7f + sinf(a0) * 0.45f, -cosf(a0) * 0.6f), v3(-0.8f, 3.7f + sinf(a1) * 0.45f, -cosf(a1) * 0.6f), v3(0.8f, 3.7f + sinf(a1) * 0.45f, -cosf(a1) * 0.6f), v3(0.8f, 3.7f + sinf(a0) * 0.45f, -cosf(a0) * 0.6f), 0xA8261C, k < 2 ? 1.0f : 0.85f);
            for (int e = -1; e <= 1; e += 2) mb_quad(&pm, v3(e * 0.8f, 3.7f, 0), v3(e * 0.8f, 3.7f + sinf(a0) * 0.45f, -cosf(a0) * 0.6f), v3(e * 0.8f, 3.7f + sinf(a1) * 0.45f, -cosf(a1) * 0.6f), v3(e * 0.8f, 3.7f, 0), 0xA8261C, 0.8f);
        }
        mb_box(&pm, v3(0.8f, 3.25f, -0.4f), v3(0.86f, 3.45f, 0.4f), 0x1B1B1B);
        mb_box(&pm, v3(0.8f, 3.45f, -0.45f), v3(1.0f, 3.55f, 0.45f), 0x8C231A);
        mb_box(&pm, v3(0.8f, 2.5f, -0.3f), v3(0.86f, 3.0f, 0.3f), 0xE8E6DC);
        g_sprop[2] = mb_finish(&pm, "postbox");
        mb_begin(&pm, a, 4.0f); /* traffic cone */
        mb_box(&pm, v3(-0.85f, 0, -0.85f), v3(0.85f, 0.2f, 0.85f), 0x2A2C2E);
        turned(&pm, 8, 0.66f, 0.5f, 0.2f, 0.9f, 0xC8581C, 0);
        turned(&pm, 8, 0.5f, 0.36f, 0.9f, 1.5f, 0xE8E6DC, 0);
        turned(&pm, 8, 0.36f, 0.14f, 1.5f, 2.4f, 0xC8581C, 1);
        g_sprop[3] = mb_finish(&pm, "cone");
        mb_begin(&pm, a, 4.0f);
        barrel_at(&pm, v3(0, 0, 0), 1.0f);
        g_sprop[4] = mb_finish(&pm, "barrel");
        mb_begin(&pm, a, 4.0f);
        crate_at(&pm, v3(0, 0, 0), 1.25f, 2.6f, 1.25f);
        g_sprop[5] = mb_finish(&pm, "crate");
        { /* car-builder bricks: P = stud pitch, H = brick height */
            const f32 P = 1.6f, H = 1.9f;
#define BP_BRICK(X0, Z0, NX, NZ, Y, COL)                                                                              \
    do {                                                                                                              \
        mb_box(&pm, v3((X0), (Y), (Z0)), v3((X0) + (NX) * P, (Y) + H, (Z0) + (NZ) * P), COL);                        \
        for (int sx = 0; sx < (NX); sx++)                                                                             \
            for (int sz = 0; sz < (NZ); sz++)                                                                         \
                mb_box(&pm, v3((X0) + sx * P + 0.45f, (Y) + H, (Z0) + sz * P + 0.45f),                              \
                       v3((X0) + sx * P + 1.15f, (Y) + H + 0.3f, (Z0) + sz * P + 1.15f), COL);                      \
    } while (0)
            mb_begin(&pm, a, 8.0f); /* flame brick: two dark grey 2x2 bricks, a round plate and a flame on top */
            mb_box(&pm, v3(-P, 0, -P), v3(P, 2 * H, P), 0x5b5f63);
            mb_box(&pm, v3(-P - 0.02f, H - 0.06f, -P - 0.02f), v3(P + 0.02f, H + 0.06f, P + 0.02f), 0x3a3d40); /* the joint */
            octa(&pm, 1.25f, 2 * H, 2 * H + 0.35f, 0x1b1b1b, 0);
            turned_at(&pm, v3(0, 2 * H + 0.35f, 0), 8, 0.75f, 1.0f, 0.5f, 0xB8481C, 0); /* the flame: round, a point bent over, a light one inside */
            turned_at(&pm, v3(0, 2 * H + 0.85f, 0), 8, 1.0f, 0.5f, 1.1f, 0xD06A20, 0);
            rod(&pm, v3(0, 2 * H + 1.95f, 0), v3(0.35f, 2 * H + 3.4f, 0.1f), 0.5f, 0.01f, 7, 0xE8A038);
            rod(&pm, v3(-0.45f, 2 * H + 1.3f, 0.3f), v3(-0.75f, 2 * H + 2.5f, 0.3f), 0.38f, 0.01f, 6, 0xE8B040);
            rod(&pm, v3(0.4f, 2 * H + 1.2f, -0.45f), v3(0.65f, 2 * H + 2.3f, -0.6f), 0.36f, 0.01f, 6, 0xE8B040);
            for (int t = 0; t < 3; t++) { /* flickering side tongues */
                f32 an = t * 2.094f, cx = cosf(an) * 0.55f, cz = sinf(an) * 0.55f;
                mb_box(&pm, v3(cx - 0.18f, 2 * H + 1.2f, cz - 0.18f), v3(cx + 0.18f, 2 * H + 2.2f + t * 0.2f, cz + 0.18f), 0xff9a18);
            }
            g_bp_flame = mb_finish(&pm, "flame brick");
            for (int v = 0; v < 2; v++) { /* knight's shield brick: 2x1x2 light grey, a shield on the front (+x) */
                mb_begin(&pm, a, 8.0f);
                BP_BRICK(-P * 0.5f, -P, 1, 2, 0.0f, 0xa0a5a9);
                BP_BRICK(-P * 0.5f, -P, 1, 2, H, 0xa0a5a9);
                u32 c0 = v ? 0xC91A09 : 0x0055BF, c1 = v ? 0xF2CD37 : 0xF4F4F4;
                f32 fx = P * 0.5f, sx = P * 0.5f + 0.18f;
                mb_box(&pm, v3(fx, 0.6f, -1.25f), v3(sx, 2.4f, 0.0f), c0); /* quartered shield */
                mb_box(&pm, v3(fx, 0.6f, 0.0f), v3(sx, 2.4f, 1.25f), c1);
                mb_box(&pm, v3(fx, 2.4f, -1.25f), v3(sx, 3.4f, 0.0f), c1);
                mb_box(&pm, v3(fx, 2.4f, 0.0f), v3(sx, 3.4f, 1.25f), c0);
                mb_box(&pm, v3(fx, 0.25f, -0.8f), v3(sx, 0.6f, 0.8f), v ? c1 : c0); /* the pointed foot */
                mb_box(&pm, v3(fx, 0.0f, -0.35f), v3(sx, 0.25f, 0.35f), v ? c1 : c0);
                mb_box(&pm, v3(sx, 2.15f, -0.18f), v3(sx + 0.06f, 2.65f, 0.18f), 0x1b1b1b); /* boss */
                mb_box(&pm, v3(sx - 0.02f, 0.55f, -1.3f), v3(sx + 0.03f, 3.45f, -1.2f), 0x6b5a2a); /* rim */
                mb_box(&pm, v3(sx - 0.02f, 0.55f, 1.2f), v3(sx + 0.03f, 3.45f, 1.3f), 0x6b5a2a);
                mb_box(&pm, v3(sx - 0.02f, 3.4f, -1.3f), v3(sx + 0.03f, 3.5f, 1.3f), 0x6b5a2a);
                g_bp_shield[v] = mb_finish(&pm, "shield brick");
            }
            static const u32 fc[5] = {0xC91A09, 0x0055BF, 0xF2CD37, 0x237841, 0xF4F4F4};
            for (int v = 0; v < 5; v++) { /* flag pole: white 2x2 brick, black pole, a flag (+x), a gold tip */
                mb_begin(&pm, a, 16.0f);
                BP_BRICK(-P, -P, 2, 2, 0.0f, v == 4 ? 0x5b5f63 : 0xF4F4F4);
                mb_box(&pm, v3(-0.2f, H, -0.2f), v3(0.2f, 11.2f, 0.2f), 0x1b1b1b);
                mb_box(&pm, v3(-0.3f, 11.2f, -0.3f), v3(0.3f, 11.7f, 0.3f), 0xF2CD37);
                mb_box(&pm, v3(0.2f, 8.0f, -0.07f), v3(4.4f, 10.9f, 0.07f), fc[v]);
                mb_box(&pm, v3(0.2f, 8.0f, -0.08f), v3(0.5f, 10.9f, 0.08f), 0x1b1b1b); /* the clips on the pole */
                g_bp_flag[v] = mb_finish(&pm, "flag pole");
            }
#undef BP_BRICK
        }
        mb_begin(&pm, a, 6.0f); /* bench: wooden slats (the back leaning) on two curved iron legs */
        for (int k = -1; k <= 1; k += 2) {
            f32 x = k * 2.6f;
            beam(&pm, v3(x, 0, -0.75f), v3(x, BENCH_SEAT - 0.25f, -0.45f), 0.14f, 0x2A2C2E), beam(&pm, v3(x, 0, 0.75f), v3(x, BENCH_SEAT - 0.25f, 0.4f), 0.14f, 0x2A2C2E);
            beam(&pm, v3(x, BENCH_SEAT - 0.35f, -0.85f), v3(x, BENCH_SEAT - 0.35f, 0.6f), 0.13f, 0x2A2C2E), beam(&pm, v3(x, BENCH_SEAT - 0.3f, 0.5f), v3(x, BENCH_SEAT + 1.9f, 1.0f), 0.13f, 0x2A2C2E);
            beam(&pm, v3(x, BENCH_SEAT + 0.75f, -0.7f), v3(x, BENCH_SEAT + 0.75f, 0.7f), 0.1f, 0x2A2C2E), beam(&pm, v3(x, BENCH_SEAT - 0.2f, -0.7f), v3(x, BENCH_SEAT + 0.75f, -0.7f), 0.1f, 0x2A2C2E);
        }
        for (int k = 0; k < 3; k++) mb_box(&pm, v3(-3.2f, BENCH_SEAT - 0.18f, -0.85f + k * 0.48f), v3(3.2f, BENCH_SEAT, -0.5f + k * 0.48f), k == 1 ? 0x6E5434 : 0x7A5E3A);
        for (int k = 0; k < 2; k++) mb_box(&pm, v3(-3.2f, BENCH_SEAT + 0.55f + k * 0.75f, 0.5f + k * 0.17f), v3(3.2f, BENCH_SEAT + 1.05f + k * 0.75f, 0.66f + k * 0.17f), k ? 0x7A5E3A : 0x6E5434);
        g_bench = mb_finish(&pm, "bench");
        { /* cafe terrace furniture (breakable, round 44): a round table with cups under an eight-sided parasol; a chair with its back at +x */
            static const u32 para[4] = {0xA8261C, 0x24508C, 0x2C6238, 0xD9A52B};
            for (int t = 0; t < 4; t++) {
                mb_begin(&pm, a, 8.0f);
                turned(&pm, 8, 0.9f, 0.9f, 0, 0.2f, 0x3A3C3E, 1);
                turned(&pm, 6, 0.2f, 0.2f, 0.2f, 2.35f, 0x3A3C3E, 0);
                turned(&pm, 8, 1.75f, 1.75f, 2.35f, 2.6f, 0xDCD6C4, 1);
                turned(&pm, 4, 0.12f, 0.12f, 2.6f, 7.7f, 0xB8B4A8, 0);
                for (int k = 0; k < 8; k++) { /* the parasol: panels by turns, a flap hanging from each */
                    f32 a0 = k * 0.7853982f + 0.3927f, a1 = a0 + 0.7853982f, c0 = cosf(a0) * 4.2f, n0 = sinf(a0) * 4.2f, c1 = cosf(a1) * 4.2f, n1 = sinf(a1) * 4.2f;
                    u32 c = k & 1 ? 0xE8E6DC : para[t];
                    mb_quad(&pm, v3(0, 7.8f, 0), v3(c1, 6.3f, n1), v3(c0, 6.3f, n0), v3(0, 7.8f, 0), c, 0.88f + 0.12f * sinf(a0 + 4.0f));
                    mb_quad(&pm, v3(c0, 6.3f, n0), v3(c1, 6.3f, n1), v3(c1, 5.9f, n1), v3(c0, 5.9f, n0), c, 0.78f);
                }
                turned(&pm, 4, 0.18f, 0.05f, 7.7f, 8.1f, 0xD9A52B, 0);
                turned_at(&pm, v3(-0.8f, 2.6f, 0.5f), 6, 0.26f, 0.32f, 0.55f, 0xE8E6DC, 1), turned_at(&pm, v3(0.75f, 2.6f, 0.6f), 6, 0.26f, 0.32f, 0.55f, 0xC2A878, 1); /* cups */
                g_cafe_table[t] = mb_finish(&pm, "cafe table");
            }
            mb_begin(&pm, a, 6.0f);
            turned_at(&pm, v3(0, 1.65f, 0), 8, 0.86f, 0.86f, 0.22f, 0x8A5E34, 1); /* seat */
            for (int l = 0; l < 4; l++) { f32 x = l & 1 ? 1.0f : -1.0f, z = l & 2 ? 1.0f : -1.0f; beam(&pm, v3(x * 0.72f, 0, z * 0.72f), v3(x * 0.5f, 1.65f, z * 0.5f), 0.09f, 0x4A3420); }
            for (int k = -1; k <= 1; k++) beam(&pm, v3(0.66f, 1.8f, k * 0.5f), v3(0.95f, 3.7f, k * 0.6f), 0.08f, 0x4A3420); /* the back: three bars and a rail */
            beam(&pm, v3(0.95f, 3.75f, -0.8f), v3(0.95f, 3.75f, 0.8f), 0.16f, 0x8A5E34);
            g_cafe_chair = mb_finish(&pm, "cafe chair");
        }
        bch_models(a);
        { /* round 72: the party house's big speaker (feet at y 0, 3.8 wide, 7.4 tall, the front at -z; party.c adds the cones) */
            mb_begin(&pm, a, 8.0f);
            mb_box(&pm, v3(-1.9f, 0.0f, -1.5f), v3(1.9f, 7.4f, 1.5f), 0x18181c);
            mb_box(&pm, v3(-1.95f, 7.1f, -1.55f), v3(1.95f, 7.45f, 1.55f), 0xff50c0);
            mb_box(&pm, v3(-1.95f, 0.0f, -1.55f), v3(1.95f, 0.3f, 1.55f), 0xff50c0);
            mb_box(&pm, v3(-1.7f, 0.5f, -1.58f), v3(1.7f, 0.65f, -1.5f), 0x4a4a52);
            mb_box(&pm, v3(-1.7f, 6.9f, -1.58f), v3(1.7f, 7.05f, -1.5f), 0x4a4a52);
            g_party_cab = mb_finish(&pm, "party speaker");
        }
        { /* 16-12: Radio Bricks' studio. The microphone on its desk stand (origin = the desk top; the head at y 1.3..2.1, towards -z) */
            mb_begin(&pm, a, 4.0f);
            mb_box(&pm, v3(-0.5f, 0.0f, -0.5f), v3(0.5f, 0.15f, 0.5f), 0x1c1c22);
            mb_box(&pm, v3(-0.07f, 0.15f, -0.07f), v3(0.07f, 1.3f, 0.07f), 0x9a9aa2);
            mb_box(&pm, v3(-0.07f, 1.2f, -0.6f), v3(0.07f, 1.32f, 0.07f), 0x9a9aa2); /* the boom towards the host */
            mb_box(&pm, v3(-0.32f, 1.25f, -0.95f), v3(0.32f, 2.1f, -0.35f), 0x2a2a30);  /* the shock mount */
            mb_box(&pm, v3(-0.26f, 1.35f, -1.0f), v3(0.26f, 2.0f, -0.3f), 0xb8b8c0);    /* the grille */
            mb_box(&pm, v3(-0.3f, 1.55f, -1.08f), v3(0.3f, 1.8f, -0.22f), 0xC91A09);    /* a red band */
            g_rs_mic = mb_finish(&pm, "radio mic");
            /* a computer: screen (front -z), keyboard, tower (origin = the table top) */
            mb_begin(&pm, a, 4.0f);
            mb_box(&pm, v3(-1.4f, 0.6f, -0.2f), v3(1.4f, 2.4f, 0.2f), 0x2a2a30);
            mb_box(&pm, v3(-1.25f, 0.75f, -0.24f), v3(1.25f, 2.25f, -0.2f), 0x3a7ad8);
            mb_box(&pm, v3(-1.0f, 1.5f, -0.26f), v3(0.2f, 1.7f, -0.24f), 0xF4F4F4);
            mb_box(&pm, v3(-1.0f, 1.1f, -0.26f), v3(0.7f, 1.3f, -0.24f), 0x7ad87a);
            mb_box(&pm, v3(-0.2f, 0.0f, -0.15f), v3(0.2f, 0.6f, 0.15f), 0x2a2a30);
            mb_box(&pm, v3(-0.6f, 0.0f, -0.25f), v3(0.6f, 0.08f, 0.25f), 0x2a2a30);
            mb_box(&pm, v3(-1.1f, 0.0f, -1.3f), v3(1.1f, 0.15f, -0.6f), 0xd8d8dc); /* the keyboard */
            mb_box(&pm, v3(1.6f, 0.0f, -0.7f), v3(2.3f, 2.2f, 0.7f), 0x3a3a42);   /* the tower */
            mb_box(&pm, v3(1.75f, 1.8f, -0.72f), v3(1.9f, 1.95f, -0.7f), 0x40ff40);
            g_rs_pc = mb_finish(&pm, "radio computer");
            /* a studio monitor speaker (origin = the bottom, cones at -z) */
            mb_begin(&pm, a, 4.0f);
            mb_box(&pm, v3(-0.7f, 0.0f, -0.6f), v3(0.7f, 2.2f, 0.6f), 0x1c1c22);
            mb_box(&pm, v3(-0.45f, 0.3f, -0.64f), v3(0.45f, 1.2f, -0.6f), 0x4a4a52);
            mb_box(&pm, v3(-0.25f, 1.45f, -0.64f), v3(0.25f, 1.95f, -0.6f), 0x4a4a52);
            mb_box(&pm, v3(-0.7f, 2.05f, -0.62f), v3(0.7f, 2.2f, -0.6f), 0xF2CD37);
            g_rs_spk = mb_finish(&pm, "radio speaker");
            /* the barricade: a steel grate over the door (origin = the threshold, 8 wide, 8.5 high) */
            mb_begin(&pm, a, 10.0f);
            for (int k = 0; k < 9; k++) mb_box(&pm, v3(-4.0f + k * 1.0f - 0.12f, 0.0f, -0.12f), v3(-4.0f + k * 1.0f + 0.12f, 8.5f, 0.12f), 0x5a5a62);
            for (int k = 0; k < 4; k++) mb_box(&pm, v3(-4.1f, 0.6f + k * 2.4f, -0.2f), v3(4.1f, 0.9f + k * 2.4f, 0.2f), 0x44444c);
            mb_box(&pm, v3(-1.0f, 3.6f, -0.35f), v3(1.0f, 4.8f, -0.2f), 0xF2CD37); /* a padlock-ish plate */
            mb_box(&pm, v3(-0.35f, 3.9f, -0.45f), v3(0.35f, 4.4f, -0.35f), 0x1c1c22);
            g_rs_grate = mb_finish(&pm, "radio grate");
            /* planks nailed across a window (origin = the window's middle, 10 wide, 5.5 high, in the plane z 0) */
            mb_begin(&pm, a, 7.0f);
            for (int k = 0; k < 3; k++) {
                f32 y = -1.8f + k * 1.8f;
                mb_box(&pm, v3(-5.4f, y - 0.4f, -0.3f), v3(5.4f, y + 0.4f, 0.0f), (k & 1) ? 0x8a6038 : 0x7a5230);
            }
            Vec3 q[4] = {v3(-5.0f, -2.9f, -0.45f), v3(-4.2f, -2.9f, -0.45f), v3(5.0f, 2.9f, -0.45f), v3(4.2f, 2.9f, -0.45f)};
            mb_quad(&pm, q[0], q[3], q[2], q[1], 0x6a4426, 1.0f); /* (a diagonal plank) */
            g_rs_planks = mb_finish(&pm, "radio planks");
        }
        { /* round 52: the market stalls are breakable props too (a counter, posts, a striped awning, goods) */
            static const u32 stripe[4][2] = {{0xA8261C, 0xE8E6DC}, {0x24508C, 0xE8E6DC}, {0xD9A52B, 0xA8261C}, {0x2C6238, 0xE8E6DC}};
            static const u32 goods[4] = {0xA8261C, 0xD9A52B, 0x5E7A34, 0xC07830};
            for (int k = 0; k < 4; k++) {
                mb_begin(&pm, a, 10.0f);
                art_box(&pm, ART_FENCE, v3(-4.9f, 0, -2.3f), v3(4.9f, 3.0f, 2.4f), 0xF0DCB8, 4.0f); /* the counter: old boards, a top sticking out */
                mb_box(&pm, v3(-5.2f, 3.0f, -2.7f), v3(5.2f, 3.25f, 2.6f), 0x9A7648);
                for (int p = 0; p < 4; p++) turned_at(&pm, v3((p & 1) ? 4.9f : -4.9f, 0, (p & 2) ? 2.6f : -2.7f), 6, 0.3f, 0.24f, (p & 2) ? 8.4f : 7.1f, 0x5E4A32, 0);
                awning(&pm, v3(-5.6f, 8.6f, 3.2f), v3(11.2f, 0, 0), v3(0, -1.6f, -6.6f), 7, stripe[k], 2);
                for (int g = 0; g < 3; g++) { /* three trays tipped towards the buyers, heaped with fruit */
                    f32 x = -3.3f + g * 3.3f;
                    u32 c = goods[(k + g) & 3];
                    mb_quad(&pm, v3(x - 1.4f, 3.3f, -2.2f), v3(x - 1.4f, 4.4f, 0.8f), v3(x + 1.4f, 4.4f, 0.8f), v3(x + 1.4f, 3.3f, -2.2f), 0x6E5434, 1.0f);
                    mb_box(&pm, v3(x - 1.5f, 3.25f, -2.4f), v3(x + 1.5f, 3.75f, -2.2f), 0x7E6444);
                    for (int f = 0; f < 6; f++) { /* (round: a lower and an upper half) */
                        Vec3 q = v3(x - 0.9f + (f % 3) * 0.9f, 3.45f + (f / 3) * 0.5f, -1.6f + (f / 3) * 1.3f);
                        turned_at(&pm, q, 7, 0.26f, 0.45f, 0.32f, c, 0), turned_at(&pm, v3(q.x, q.y + 0.32f, q.z), 7, 0.45f, 0.18f, 0.36f, c, 1);
                    }
                }
                g_stall[k] = mb_finish(&pm, "market stall");
            }
        }
        { /* 29-12: low garden fence - pointed pales of uneven height on two rails, a thicker post with a cap at every joint */
            const u32 PALE = 0xE0DCCC, POST = 0xCFC9B6;
            mb_begin(&pm, a, 12.0f);
            for (int k = 0; k < 2; k++) mb_box(&pm, v3(0, 0.55f + k * 0.95f, -0.02f), v3(10, 0.8f + k * 0.95f, 0.16f), POST);
            for (int k = 0; k < 9; k++) {
                f32 x = 1.0f + k * 1.0f, h = 2.05f + 0.13f * (f32)((k * 5) % 3), w = 0.27f;
                for (int f = 0; f < 2; f++) { /* front and back: a board and its point */
                    f32 z = f ? 0.0f : -0.18f, sh = f ? 0.72f : 0.95f;
                    mb_quad(&pm, v3(x - w, 0.05f, z), v3(x - w, h, z), v3(x + w, h, z), v3(x + w, 0.05f, z), PALE, sh);
                    mb_quad(&pm, v3(x - w, h, z), v3(x, h + 0.42f, z), v3(x, h + 0.42f, z), v3(x + w, h, z), PALE, sh);
                }
                mb_quad(&pm, v3(x - w, 0.05f, -0.18f), v3(x - w, h, -0.18f), v3(x - w, h, 0), v3(x - w, 0.05f, 0), PALE, 0.6f);
                mb_quad(&pm, v3(x + w, 0.05f, -0.18f), v3(x + w, h, -0.18f), v3(x + w, h, 0), v3(x + w, 0.05f, 0), PALE, 0.8f);
            }
            mb_box(&pm, v3(-0.32f, 0, -0.3f), v3(0.32f, 2.5f, 0.34f), POST);
            mb_box(&pm, v3(-0.45f, 2.5f, -0.43f), v3(0.45f, 2.7f, 0.47f), PALE);
            turned(&pm, 4, 0.5f, 0.02f, 2.7f, 3.1f, PALE, 0);
            g_fence[0] = mb_finish(&pm, "picket fence");
            /* high fence: old boards (a picture of them, tools/art/fence_wood.png), every board its own height and point, a round
             * pole with rope at the joint */
            mb_begin(&pm, a, 12.0f);
            u32 wood = art_tex(ART_FENCE);
            static const f32 top[8] = {5.0f, 4.7f, 5.2f, 4.85f, 5.05f, 4.6f, 5.15f, 4.8f};
            for (int k = 0; k < 8; k++) {
                f32 x0 = k * 1.25f + 0.04f, x1 = x0 + 1.17f, xm = (x0 + x1) * 0.5f, h = top[k], u0 = (k & 3) * 0.25f, u1 = u0 + 0.25f;
                u32 tint = (k * 3) % 4 == 0 ? 0xD8D0C4 : (k & 1) ? 0xF4ECE0 : 0xFFFFFF;
                mb_texture(&pm, wood);
                for (int f = 0; f < 2; f++) {
                    f32 z = f ? 0.12f : -0.12f, sh = f ? 0.78f : 1.0f;
                    mb_quad_uv(&pm, v3(x0, 0, z), v3(x0, h, z), v3(x1, h, z), v3(x1, 0, z), u0, 1, u1, 0.12f, tint, sh);
                    const Vec3 t[3] = {v3(x0, h, z), v3(xm, h + 0.55f, z), v3(x1, h, z)};
                    const f32 uv[6] = {u0, 0.12f, (u0 + u1) * 0.5f, 0, u1, 0.12f};
                    u32 c = (u32)(((tint >> 16) & 255) * sh) << 16 | (u32)(((tint >> 8) & 255) * sh) << 8 | (u32)((tint & 255) * sh);
                    const u32 cc[3] = {c, c, c};
                    mb_tri(&pm, t, uv, cc);
                }
                mb_texture(&pm, 0);
            }
            for (int k = 0; k < 2; k++) mb_box(&pm, v3(0, 1.0f + k * 2.6f, 0.12f), v3(10, 1.45f + k * 2.6f, 0.34f), 0x54422E);
            turned(&pm, 6, 0.46f, 0.38f, 0, 5.7f, 0x5E4A32, 1);
            turned(&pm, 6, 0.38f, 0.04f, 5.7f, 6.3f, 0x8A7450, 0);
            for (int k = 0; k < 2; k++) turned(&pm, 6, 0.52f, 0.52f, 1.05f + k * 2.6f, 1.4f + k * 2.6f, 0xB49C68, 1); /* rope */
            g_fence[1] = mb_finish(&pm, "plank fence");
        }
        mb_begin(&pm, a, 12.0f); /* lookout platform: planks on beams with a low rim */
        art_box(&pm, ART_FENCE, v3(-9, -0.5f, -9), v3(9, 0, 9), 0xF0DCB8, 6.0f);
        for (int k = -1; k <= 1; k += 2) {
            mb_box(&pm, v3(-9, -1.4f, k * 4 - 0.4f), v3(9, -0.5f, k * 4 + 0.4f), 0x5a3a20);
            mb_box(&pm, v3(k * 9 - 0.3f, 0, -9), v3(k * 9 + 0.3f, 0.6f, 9), 0x5a3a20);
        }
        g_nest = mb_finish(&pm, "lookout platform");
        mb_begin(&pm, a, 20.0f); /* the wooden top over the whole end block of the nest: 31.5 (b) x 32.5 (a) of planks */
        mb_box(&pm, v3(-15.75f, -2.4f, -16.25f), v3(15.75f, 0.1f, 16.25f), 0x3a2a1a); /* a thick roof, not a board */
        for (int k = 0; k < 11; k++) mb_box(&pm, v3(-15.25f, 0.1f, -15 + k * 3.0f), v3(15.25f, 0.3f, -14.4f + k * 3.0f), 0x5a3a20);
        g_lid = mb_finish(&pm, "nest lid");
        mb_begin(&pm, a, 30.0f); /* ladder: rails along y, rungs across x */
        for (int k = -1; k <= 1; k += 2) turned_at(&pm, v3(k * 1.6f, 0, 0), 5, 0.3f, 0.24f, 27.5f, 0x6E5434, 1);
        for (f32 y = 1.0f; y < 27.0f; y += 1.5f) beam(&pm, v3(-1.85f, y + 0.15f, 0), v3(1.85f, y + 0.15f, 0), 0.13f, 0x8A6A42);
        g_ladder = mb_finish(&pm, "ladder");
    }
    w->nwalk = 0;

    /* The pirate island with the sea all round it (LEGO City, the knight district, the highways and the portals to
     * the race tracks are gone - archive/lego_city/ has the old code). Its centre stays where it was, so positions
     * in the notes / from the player still match. */
    (void)names;
    (void)nworlds;
    set_theme(&g_themes[0]);
    island_generate(v3(ISL_CX, 0, 0));
    free(g_rd), free(g_rh), free(g_nat), free(g_sunlit);
    g_nat = NULL, g_sunlit = NULL;
    g_rd = g_rh = NULL;
    { /* sea floor round the island (below the water: you sink and come back) */
        f32 hx0 = ISL_CX - ISL_HALF, hx1 = ISL_CX + ISL_HALF, hz0 = -ISL_HALF, hz1 = ISL_HALF, y = -8.0f, M = SEA_MARGIN + 200.0f;
        cquad(v3(hx0 - M, y, hz0 - M), v3(hx0 - M, y, hz1 + M), v3(hx0, y, hz1 + M), v3(hx0, y, hz0 - M), S_GRASS); /* west */
        cquad(v3(hx1, y, hz0 - M), v3(hx1, y, hz1 + M), v3(hx1 + M, y, hz1 + M), v3(hx1 + M, y, hz0 - M), S_GRASS); /* east */
        cquad(v3(hx0, y, hz0 - M), v3(hx0, y, hz0), v3(hx1, y, hz0), v3(hx1, y, hz0 - M), S_GRASS);                 /* north */
        cquad(v3(hx0, y, hz1), v3(hx0, y, hz1 + M), v3(hx1, y, hz1 + M), v3(hx1, y, hz1), S_GRASS);                 /* south */
    }

    Vec3 *cv = (Vec3 *)arena_alloc(a, sizeof(Vec3) * g_ncv, 4);
    { const char *dq = plat_getenv("BRW_DBG_COLL"); float qx, qz; /* test hook BRW_DBG_COLL=x,z: list collision tris near a point */
      if (dq && sscanf(dq, "%f,%f", &qx, &qz) == 2)
        for (int i = 0; i < g_nct; i++) {
            Vec3 A = g_cv[g_ct[i].a], B = g_cv[g_ct[i].b], C = g_cv[g_ct[i].c];
            f32 mx = (A.x + B.x + C.x) / 3, mz = (A.z + B.z + C.z) / 3;
            if (fabsf(mx - qx) < 7 && fabsf(mz - qz) < 7)
                LOG("ct %d s%d (%.1f %.1f %.1f) (%.1f %.1f %.1f) (%.1f %.1f %.1f)", i, g_ct[i].surf, A.x, A.y, A.z, B.x, B.y, B.z, C.x, C.y, C.z);
        } }
    CollTri *ct = (CollTri *)arena_alloc(a, sizeof(CollTri) * g_nct, 4);
    if (cv && ct) {
        memcpy(cv, g_cv, sizeof(Vec3) * g_ncv);
        memcpy(ct, g_ct, sizeof(CollTri) * g_nct);
    }
    free(g_cv), free(g_ct), free(g_cvh);
    g_cvh = NULL;
    g_cv = NULL, g_ct = NULL;
    if (!cv || !ct) return NULL;
    w->verts = cv;
    w->tris = ct;
    w->ntris = g_nct;
    w->nsurf = S_COUNT;
    w->surf_names = g_surf;
    w->spawn = v3(ISL_CX, 10.0f, 0);
    w->spawn_fwd = v3(0, 0, 1);
    if (g_has_isl_spawn) {
        w->spawn = g_isl_spawn;
        w->spawn_fwd = g_isl_spawn_fwd;
        /* the player's places (PC coordinates, 04-12-2026): the car at (-1409, -26) in the pirates' base, Redbeard at
         * (-1374, -19) looking at it (car_spawn / spawn_player put both on the ground) */
        w->spawn = v3(-1409.0f, 11.0f, -26.0f);
        w->spawn_hero = v3(-1374.0f, 9.0f, -19.0f);
        w->spawn_fwd = v3(-1.0f, 0, 0); /* 19-12: the car points west along the road (out of the base, at the town) - the road
                                         * sample's direction had turned it sideways */
    }
    /* place names for the HUD (the last zone that fits wins) */
    w->zones[w->nzones].center = v3(ISL_CX, 0, 0);
    w->zones[w->nzones].half = ISL_HALF + SEA_MARGIN;
    w->zones[w->nzones].name = g_themes[0].name;
    w->nzones++;
    if (w->nzones < 8) { /* the knights' little island (after the island: the last zone that fits wins) */
        w->zones[w->nzones].center = g_mini_c;
        w->zones[w->nzones].half = MINI_R + 25.0f;
        w->zones[w->nzones].name = "THE KNIGHTS' CASTLE";
        w->nzones++;
    }
    if (w->nzones < 8 && g_des_c.y > -999.0f) {
        w->zones[w->nzones].center = g_des_c;
        w->zones[w->nzones].half = MINI_R + 25.0f;
        w->zones[w->nzones].name = "THE DESERT TOWN"; /* (part of the island now) */
        w->nzones++;
    }
    { const char *dq = plat_getenv("BRW_INSTDBG"); float qx, qz; /* test hook: instances near x,z */
      if (dq && sscanf(dq, "%f,%f", &qx, &qz) == 2)
        for (int i = 0; i < w->ninst; i++)
            if (fabsf(w->inst[i].pos.x - qx) < 40 && fabsf(w->inst[i].pos.z - qz) < 40)
                LOG("inst %d %s at %.0f %.0f %.0f r %.0f", i, w->inst[i].model->name ? w->inst[i].model->name : "?",
                    w->inst[i].pos.x, w->inst[i].pos.y, w->inst[i].pos.z, w->inst[i].radius);
      if (dq && sscanf(dq, "%f,%f", &qx, &qz) == 2) /* (and the walk lanes there: index, point, 'brk' = no path on to the next) */
          for (int i = 0; i < w->nwalk; i++)
              if (fabsf(w->walk[i].x - qx) < 30 && fabsf(w->walk[i].z - qz) < 30)
                  LOG("walk %d at %.1f %.1f %.1f%s", i, w->walk[i].x, w->walk[i].y, w->walk[i].z, w->walk_brk[i] ? " brk" : ""); }
    world_finalize(w, a);
    LOG("world: %d breakable props, %d lamps, %d posts, %d power-up spots, %d ladders", w->nbrk, w->nlamps, w->nposts, w->npu_spot, w->nlad);
    if (plat_getenv("BRW_SITES"))
        for (int k = 0; k < w->npu_spot; k++) LOG("power-up spot %d at %.0f %.1f %.0f type %d", k, w->pu_spot[k].x, w->pu_spot[k].y, w->pu_spot[k].z, w->pu_type[k]);
    LOG("  treasure table at %.0f %.1f %.0f (yaw %.2f); treasures %.0f %.0f | %.0f %.0f | %.0f %.0f | %.0f %.0f", w->table_c.x, w->table_c.y, w->table_c.z, w->table_yaw, w->treasure_at[0].x, w->treasure_at[0].z, w->treasure_at[1].x, w->treasure_at[1].z, w->treasure_at[2].x, w->treasure_at[2].z, w->treasure_at[3].x, w->treasure_at[3].z);
    for (int k = 0; k < w->nwspot; k++) LOG("  weapon spot %d (kind %d) at %.0f %.1f %.0f", k, w->wspot[k].kind, w->wspot[k].p.x, w->wspot[k].p.y, w->wspot[k].p.z);
    LOG("world: %d instances, %d portals, %d coll tris (%d verts, %d shared%s), %u KB", w->ninst, w->nportals, w->ntris, g_ncv, g_cv_shared, g_ncv + 4 > MAX_CV || g_nct + 2 > MAX_CT ? " - FULL: things built late have no collision" : "",
        (unsigned)(arena_mark(a) >> 10));
    if (plat_getenv("BRW_MEMMAP")) {
        extern u32 g_mb_bytes[3];
        LOG("memmap world: %u models built (so far): vertices %u KB, indices %u KB; places %u KB (%d of %d), collision %u KB + cells %u KB, lanes %u KB, World %u KB", g_mb_bytes[2], g_mb_bytes[0] >> 10, g_mb_bytes[1] >> 10,
            (unsigned)(sizeof(WorldInst) * MAX_INST >> 10), w->ninst, MAX_INST, (unsigned)((sizeof(Vec3) * g_ncv + (sizeof(CollTri) + sizeof(Vec3)) * w->ntris) >> 10), (unsigned)(w->cell_first[w->gw * w->gh] * 2 >> 10),
            (unsigned)(sizeof(Vec3) * MAX_WALK >> 10), (unsigned)(sizeof(World) >> 10));
    }
    return w;
}

World *world_generate(Arena *a, const char *root, const char (*names)[64], int nworlds) {
    mb_plain(plat_getenv("BRW_NOPLAIN") ? 0 : art_tex(ART_PLAIN)); /* (everything plain in the world gets a quiet surface) */
    World *w = generate(a, root, names, nworlds);
    mb_plain(0);
    return w;
}
