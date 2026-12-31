/* the jetpack (see jetpack.h) */
#include "jetpack.h"
#include "giga.h"
#include "keys.h"
#include "../asset/meshbuild.h"
#include "../asset/shapes.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include <math.h>
#include <stdio.h>

#define JET_TOP 200.0f      /* how high over the island's sea it goes */
#define JET_TOP_ICE 120.0f  /* over the Ice Planet's ground */
#define NOZZLE_Y -1.45f
#define NOZZLE_Z 0.52f

static Model *g_pack;
static Sound *g_snd;
static f32 g_k; /* how hard it burns, smoothed 0..1 */
static int g_ch = -1;

void jetpack_init(Arena *a, const char *root) { /* x forward, z to the side: two white tanks with red tops on a grey plate, nozzles below */
    MeshBuilder mb;
    g_k = 0, g_ch = -1;
    if (!mb_begin(&mb, a, 2.5f)) return;
    mb_box(&mb, v3(0.05f, -0.85f, -0.6f), v3(0.4f, 0.8f, 0.6f), 0x4A4D50);
    mb_box(&mb, v3(-0.3f, -0.25f, -0.18f), v3(0.1f, 0.35f, 0.18f), 0x24508C);
    for (int s = -1; s <= 1; s += 2) {
        f32 z = NOZZLE_Z * (f32)s;
        sh_rod(&mb, v3(-0.15f, -0.95f, z), v3(-0.15f, 0.75f, z), 0.42f, 0.42f, 10, 0xE8E6DC, 1);
        sh_rod(&mb, v3(-0.15f, 0.25f, z), v3(-0.15f, 0.45f, z), 0.44f, 0.44f, 10, 0xA8261C, 0);
        sh_rod(&mb, v3(-0.15f, 0.75f, z), v3(-0.15f, 1.3f, z), 0.42f, 0.1f, 10, 0xA8261C, 1);
        sh_rod(&mb, v3(-0.15f, NOZZLE_Y, z), v3(-0.15f, -0.95f, z), 0.4f, 0.2f, 10, 0x4A4D50, 1);
    }
    g_pack = mb_finish(&mb, "jetpack");
    g_snd = snd_load(a, root, "sfx/jetpack.bra"); /* (tools/sfx_jetpack.py) */
}

const Model *jetpack_model(void) { return g_pack; }

static int has(const Play *p) { return p->cmb->power == PU_JET && p->have_hero && !p->pl->in_car && p->cmb->dead_t <= 0 && !giga_active(); }

void jetpack_edge(Play *p, Vec3 from) {
    Actor *h = &p->pl->hero;
    const World *w = p->w;
    f32 th;
    if (h->jet <= 0 || h->on_ground || (w->planet_m && h->pos.y > w->planet_c.y - 60.0f)) return;
    if (world_terrain(w, h->pos.x, h->pos.z, &th, NULL) || world_sea_out(w, h->pos) <= world_sea_out(w, from)) return;
    if (world_terrain(w, h->pos.x, from.z, &th, NULL)) h->pos.z = from.z, h->vel.z = 0; /* (along the edge he glides) */
    else if (world_terrain(w, from.x, h->pos.z, &th, NULL)) h->pos.x = from.x, h->vel.x = 0;
    else h->pos.x = from.x, h->pos.z = from.z, h->vel.x = h->vel.z = 0;
}

void jetpack_update(Play *p, f32 dt) {
    Actor *h = &p->pl->hero;
    const World *w = p->w;
    static int told;
    int on = has(p);
    /* (up on the planet: over its ground; else over the sea) */
    f32 ice = w->planet_m ? w->planet_c.y : 1e9f;
    h->jet = !on ? 0.0f : h->pos.y > ice - 60.0f ? ice + JET_TOP_ICE : w->sea_level + JET_TOP;
    if (!on) h->jetting = 0;
    if (on && !told && p->cmb->msg_t <= 0) { /* (after "JETPACK BOUGHT") */
        key_text(p->cmb->msg, sizeof p->cmb->msg, "[ROCKET] HOLD {A}: FLY");
        p->cmb->msg_t = 4.0f, told = 1;
    }
    if (!on) told = 0;
    f32 want = h->jetting && !p->pl->swimming ? 1.0f : on && !h->on_ground && !p->pl->swimming ? 0.25f : 0.0f;
    g_k += (want - g_k) * CLAMP(8.0f * dt, 0.0f, 1.0f);
    const Sound *s = g_snd ? g_snd : p->sfx->nitro;
    if (s && g_k > 0.03f) {
        f32 pitch = 0.85f + 0.2f * g_k;
        if (g_ch < 0 || !snd_playing(g_ch)) g_ch = snd_play(s, 0.01f, pitch, 0, 1);
        snd_set(g_ch, 1.1f * g_k, pitch, 0);
    } else if (g_ch >= 0) snd_stop(g_ch), g_ch = -1;
    if (TESTENV("BRW_LOGJET") && p->frame % 30 == 0) LOG("jet f%d: %.1f %.1f %.1f vy %.1f on %d burn %d ground %d hp %.1f", p->frame, h->pos.x, h->pos.y, h->pos.z, h->vel.y, on, h->jetting, h->on_ground, p->cmb->hp);
}

void jetpack_draw(Play *p) {
    const Actor *h = &p->pl->hero;
    if (!has(p) || !g_pack) return;
    f32 sc = h->draw_scale > 0 ? h->draw_scale : 1.0f, cy = cosf(h->yaw), sy = sinf(h->yaw);
    Vec3 f = v3(cy, 0, -sy), sd = v3_cross(f, v3(0, 1, 0));
    Vec3 q = v3_add(h->pos, v3_add(v3(0, (h->hip_height + 2.4f) * sc, 0), v3_scale(f, -1.15f * sc)));
    Mat4 m = {{f.x * sc, 0, f.z * sc, 0, 0, sc, 0, 0, sd.x * sc, 0, sd.z * sc, 0, q.x, q.y, q.z, 1}};
    r_draw_model(g_pack, &m);
    if (g_k < 0.05f) return;
    for (int s = -1; s <= 1; s += 2)
        for (int j = 0; j < 3; j++) { /* the flames: three blobs a nozzle, smaller and smaller */
            f32 fl = 0.8f + 0.3f * sinf((f32)p->now * 33.0f + (f32)j * 1.9f + (f32)s);
            Vec3 e = v3_add(m4_point(&m, v3(-0.15f, NOZZLE_Y, NOZZLE_Z * (f32)s)), v3(0, -(0.15f + 0.6f * (f32)j) * g_k * sc, 0));
            combat_fireball(e, (0.36f - 0.09f * (f32)j) * fl * (0.4f + 0.6f * g_k) * sc);
        }
}
