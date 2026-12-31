/* Fire on the roofs (see housefire.h) */
#include "housefire.h"
#include "atmos.h"
#include "../asset/meshbuild.h"
#include "../asset/shapes.h"
#include "../platform/platform.h"
#include "../render/render.h"

#include <math.h>
#include <string.h>

#define FIRES 4
#ifdef __3DS__
#define SPOTS 7
#else
#define SPOTS 12
#endif
#define HIGH 7.0f     /* a roof is at least so high over the land ... */
#define TOO_HIGH 60.0f /* ... and no tower */
#define APART 26.0f   /* one fire a house */

static struct { f32 t; int n; Vec3 c, p[SPOTS]; } H[FIRES];
static f32 g_clock;
static Model *g_flame;

void housefire_check(const World *w) {
    for (int i = 0; i < w->nhouse; i++) { Vec3 q; int ok = housefire_roof(w, w->house[i].x, w->house[i].z, &q); GroundHit g; int gr = world_ground(w, w->house[i].x, w->house[i].z, w->house_top[i] + 0.5f, &g); LOG("house %d at %.0f %.1f %.0f top %.1f: roof %d %.1f (ground %d %.1f)", i, w->house[i].x, w->house[i].y, w->house[i].z, w->house_top[i], ok, ok ? q.y : 0, gr, gr ? g.y : 0); }
}
void housefire_init(Arena *a) {
    MeshBuilder mb;
    memset(H, 0, sizeof H);
    if (mb_begin(&mb, a, 4.0f)) { /* a tongue of fire, 3 high: narrow at the root, a belly, a bent tip; a lighter one in front on either side */
        sh_rod(&mb, v3(0, -0.4f, 0), v3(0, 0.7f, 0), 0.55f, 0.95f, 6, 0xEE8230, 0);
        sh_rod(&mb, v3(0, 0.7f, 0), v3(0.1f, 1.7f, 0), 0.95f, 0.55f, 6, 0xEE8230, 0);
        sh_rod(&mb, v3(0.1f, 1.7f, 0), v3(-0.25f, 3.0f, 0), 0.55f, 0.02f, 6, 0xE06A2C, 0);
        for (int s = -1; s <= 1; s += 2) {
            sh_rod(&mb, v3(0.1f, -0.3f, s * 0.55f), v3(0.1f, 0.6f, s * 0.6f), 0.3f, 0.52f, 5, 0xF6D050, 0);
            sh_rod(&mb, v3(0.1f, 0.6f, s * 0.6f), v3(0, 1.8f, s * 0.35f), 0.52f, 0.02f, 5, 0xF6D050, 0);
        }
        g_flame = mb_finish(&mb, "roof flame");
    }
}
static void put(const Model *m, Vec3 p, f32 yaw, f32 w, f32 h, f32 lean) {
    f32 c = cosf(yaw), s = sinf(yaw);
    Mat4 x = {{c * w, 0, -s * w, 0, lean * h, h, 0, 0, s * w, 0, c * w, 0, p.x, p.y, p.z, 1}};
    if (m) r_draw_model(m, &x);
}

static int roof(const World *w, int i, f32 x, f32 z, Vec3 *top) { /* the roof of house i there */
    GroundHit g;
    if (!world_ground(w, x, z, w->house_top[i] + 0.5f, &g) || g.y < w->house[i].y + HIGH) return 0;
    *top = v3(x, g.y, z);
    return 1;
}
static int nearest(const World *w, Vec3 q, f32 r) {
    int best = -1;
    for (int i = 0; i < w->nhouse; i++) if (v3_dist_xz(w->house[i], q) < r) r = v3_dist_xz(w->house[i], q), best = i;
    return best;
}
int housefire_roof(const World *w, f32 x, f32 z, Vec3 *top) {
    int i = nearest(w, v3(x, 0, z), 13.0f);
    return i >= 0 && w->house_top[i] - w->house[i].y < TOO_HIGH && roof(w, i, x, z, top);
}
static int burning(Vec3 q) {
    for (int i = 0; i < FIRES; i++) if (H[i].t > 0 && v3_dist_xz(H[i].c, q) < APART) return 1;
    return 0;
}
int housefire_find(const World *w, Vec3 at, Vec3 f, Vec3 *top) {
    f32 best = 75.0f;
    int found = 0;
    for (int i = 0; i < w->nhouse; i++) {
        Vec3 d = v3_sub(w->house[i], at), q;
        f32 l = sqrtf(d.x * d.x + d.z * d.z) + 1e-3f;
        if (l < 24.0f || l >= best || (d.x * f.x + d.z * f.z) / l < 0.3f || fabsf(d.y) > 25.0f || burning(w->house[i]) || !housefire_roof(w, w->house[i].x, w->house[i].z, &q)) continue;
        best = l, *top = q, found = 1;
    }
    return found;
}
int housefire_light(const World *w, Vec3 top) {
    int k = 0, house = nearest(w, top, 16.0f);
    if (house < 0 || burning(top)) return 0;
    for (int i = 1; i < FIRES; i++) if (H[i].t < H[k].t) k = i;
    H[k].t = HFIRE_T, H[k].n = 0, H[k].c = top;
    for (int i = 0; i < 40 && H[k].n < SPOTS; i++) { /* flames out from the middle, all over this roof */
        f32 r = 1.9f * sqrtf((f32)i), a = i * 2.4f;
        Vec3 q;
        if (roof(w, house, top.x + cosf(a) * r, top.z + sinf(a) * r, &q) && fabsf(q.y - top.y) < 9.0f && (i % (40 / SPOTS) == 0)) H[k].p[H[k].n++] = q;
    }
    if (TESTENV("BRW_LOGKAIJU")) LOG("kaiju: a roof burns at %.0f %.1f %.0f, %d flames (of %d houses)", top.x, top.y, top.z, H[k].n, w->nhouse);
    return 1;
}
void housefire_update(f32 dt) {
    g_clock += dt;
    for (int i = 0; i < FIRES; i++)
        if (H[i].t > 0 && (H[i].t -= dt) <= 0 && TESTENV("BRW_LOGKAIJU")) LOG("kaiju: the roof at %.0f %.0f is out", H[i].c.x, H[i].c.z);
}
static f32 strength(int i) { return MIN(1.0f, (HFIRE_T - H[i].t) * 0.5f + 0.2f) * MIN(1.0f, H[i].t / 6.0f); } /* (it catches, and dies down at the end) */
void housefire_draw(const Play *p) {
    for (int i = 0; i < FIRES; i++) {
        f32 d = v3_dist_xz(H[i].c, p->eye);
        if (H[i].t <= 0 || d > 650.0f || world_planet_hides(p->w, p->eye, H[i].c)) continue;
        f32 s = strength(i);
        for (int k = 0; k < H[i].n; k += d > 300.0f ? 2 : 1) {
            f32 fl = 0.85f + 0.2f * sinf(g_clock * 10.0f + k * 2.1f) + 0.12f * sinf(g_clock * 17.0f + k * 4.7f), big = s * (2.4f + 0.6f * (k % 3)) * (d > 300.0f ? 1.4f : 1.0f);
            put(g_flame, H[i].p[k], k * 1.9f, big * (1.1f - 0.2f * fl), big * fl * 1.25f, 0.22f * sinf(g_clock * 5.0f + k * 1.3f));
        }
    }
}
void housefire_glow(const Play *p) {
    for (int i = 0; i < FIRES; i++)
        if (H[i].t > 0 && !world_planet_hides(p->w, p->eye, H[i].c)) atmos_oglow(v3_add(H[i].c, v3(0, 4.0f, 0)), 17.0f, strength(i) * (0.6f + 0.1f * sinf(g_clock * 9.0f + i)), 600.0f);
}
