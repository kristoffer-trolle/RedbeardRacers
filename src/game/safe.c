/* 22-12: money safes with a sum (see safe.h) */
#include "safe.h"
#include "dungeon.h"
#include "lang.h"
#include "mathclass.h"
#include "mine.h"
#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include <math.h>
#include <stdio.h>

static Model *g_closed, *g_open;
static int g_kind, g_idx; /* the safe whose sum is up */

/* a round disc on the front face (x0 .. x1), n sides */
static void disc(MeshBuilder *mb, f32 x0, f32 x1, f32 y, f32 z, f32 r, int n, u32 rgb) {
    for (int k = 0; k < n; k++) {
        f32 a = 6.2831853f * (f32)k / (f32)n, b = 6.2831853f * (f32)(k + 1) / (f32)n;
        Vec3 p = v3(x1, y + r * sinf(a), z + r * cosf(a)), q = v3(x1, y + r * sinf(b), z + r * cosf(b)), m = v3(x1, y, z);
        const Vec3 t[3] = {m, q, p};
        const f32 uv[6] = {0};
        const u32 c[3] = {rgb, rgb, rgb};
        mb_tri(mb, t, uv, c);
        mb_quad(mb, p, q, v3(x0, q.y, q.z), v3(x0, p.y, p.z), rgb, 0.75f);
    }
}
static void handle(MeshBuilder *mb, f32 x, f32 y, f32 z) { /* a wheel with four spokes */
    mb_box(mb, v3(x, y - 0.42f, z - 0.05f), v3(x + 0.1f, y + 0.42f, z + 0.05f), 0xC0C2C0);
    mb_box(mb, v3(x, y - 0.05f, z - 0.42f), v3(x + 0.1f, y + 0.05f, z + 0.42f), 0xC0C2C0);
    disc(mb, x, x + 0.16f, y, z, 0.15f, 6, 0xD9A52B);
}

static void body(MeshBuilder *mb) { /* (front = +x: yaw_matrix turns +x to the heading) */
    mb_box(mb, v3(-1.0f, 0.18f, -1.1f), v3(1.0f, 2.6f, 1.1f), 0x4C5450);   /* the steel box */
    mb_box(mb, v3(-1.05f, 2.45f, -1.15f), v3(1.05f, 2.62f, 1.15f), 0x41464d); /* its lid edge */
    mb_box(mb, v3(-1.04f, 2.3f, -1.14f), v3(1.04f, 2.38f, 1.14f), 0xD9A52B); /* a gold band */
    for (int k = 0; k < 4; k++) /* little feet */
        mb_box(mb, v3((k & 1) ? 0.6f : -0.9f, 0.0f, (k & 2) ? 0.7f : -1.0f), v3((k & 1) ? 0.9f : -0.6f, 0.2f, (k & 2) ? 1.0f : -0.7f), 0x26292d);
}

void safe_init(Arena *a) {
    MeshBuilder mb;
    if (mb_begin(&mb, a, 3.0f)) { /* closed: the door, a gold dial, a silver handle, the hinges */
        body(&mb);
        mb_box(&mb, v3(1.0f, 0.4f, -0.9f), v3(1.14f, 2.2f, 0.9f), 0x7a8189);
        disc(&mb, 1.14f, 1.2f, 1.3f, -0.1f, 0.62f, 10, 0x5C6468);
        handle(&mb, 1.2f, 1.3f, -0.1f);
        mb_box(&mb, v3(1.14f, 0.85f, 0.45f), v3(1.32f, 1.05f, 0.75f), 0xd0d4d8);
        mb_box(&mb, v3(1.0f, 0.6f, -1.0f), v3(1.12f, 0.85f, -0.88f), 0x26292d);
        mb_box(&mb, v3(1.0f, 1.75f, -1.0f), v3(1.12f, 2.0f, -0.88f), 0x26292d);
        g_closed = mb_finish(&mb, "safe");
    }
    if (mb_begin(&mb, a, 3.2f)) { /* open: dark and empty inside, the door swung out to the side */
        body(&mb);
        mb_box(&mb, v3(0.99f, 0.4f, -0.9f), v3(1.01f, 2.2f, 0.9f), 0x121212);
        mb_box(&mb, v3(1.0f, 0.4f, -1.06f), v3(2.8f, 2.2f, -0.92f), 0x7a8189);
        mb_box(&mb, v3(2.2f, 1.15f, -1.16f), v3(2.8f, 1.75f, -1.06f), 0xD9A52B);
        g_open = mb_finish(&mb, "safe open");
    }
}

void safe_draw(Vec3 p, f32 yaw, f32 s, int open) {
    const Model *m = open ? g_open : g_closed;
    if (!m) return;
    s *= SAFE_BIG;
    f32 c = cosf(yaw) * s, n = sinf(yaw) * s;
    Mat4 x = {{c, 0, -n, 0, 0, s, 0, 0, n, 0, c, 0, p.x, p.y, p.z, 1}};
    r_draw_model(m, &x);
}

void safe_place(World *w) {
    for (int i = 0; i < w->nchests && i < MAX_CHESTS; i++) {
        Vec3 p = w->chests[i], q = v3_add(p, v3(0, 3.0f, 0)), n;
        for (int k = 0; k < 4 && world_push_sphere(w, &q, 2.6f, 0.7f, &n); k++) q.y = p.y + 3.0f;
        GroundHit g;
        f32 dx = q.x - p.x, dz = q.z - p.z;
        int ok = dx * dx + dz * dz < 4.0f * 4.0f && world_ground(w, q.x, q.z, p.y + 1.5f, &g) && fabsf(g.y - p.y) < 0.8f;
        if (ok) w->chests[i] = v3(q.x, p.y, q.z);
        if (plat_getenv("BRW_SITES")) LOG("safe %d at %.1f %.1f %.1f, moved %.1f %.1f%s", i, p.x, p.y, p.z, dx, dz, ok ? "" : " - no room, stays");
    }
}

static void push_out(Actor *h, Vec3 s, f32 scale) {
    f32 dx = h->pos.x - s.x, dz = h->pos.z - s.z, d2 = dx * dx + dz * dz, r = 1.15f * SAFE_BIG * scale + 0.7f;
    if (d2 >= r * r || h->pos.y > s.y + 2.5f * SAFE_BIG * scale || h->pos.y < s.y - 3.0f) return;
    f32 d = sqrtf(d2);
    if (d < 0.01f) dx = 1.0f, dz = 0, d = 1.0f;
    h->pos.x = s.x + dx / d * r, h->pos.z = s.z + dz / d * r;
}
void safe_push(Play *p) { /* (the mine's stand in a solid cell of their own) */
    const World *w = p->w;
    Actor *h = &p->pl->hero;
    for (int i = 0; i < w->nchests && i < MAX_CHESTS; i++) push_out(h, w->chests[i], 0.85f);
    for (int k = 0; k < 2; k++) if (p->cmb->mini[k].life > 0) push_out(h, p->cmb->mini[k].p, 0.6f);
    Vec3 d;
    if (dungeon_safe_at(&d)) push_out(h, d, 0.95f);
}

int safe_near(const Play *p, int *idx) {
    if (p->pl->in_car || !p->have_hero) return SAFE_NONE;
    Vec3 h = p->pl->hero.pos;
    int i;
    if ((i = combat_near_chest(p->cmb, p->w, h)) >= 0) { *idx = i; return SAFE_WORLD; }
    if ((i = combat_near_mini(p->cmb, h)) >= 0) { *idx = i; return SAFE_MINI; }
    if (dungeon_safe_near(p)) { *idx = 0; return SAFE_DUNGEON; }
    if ((i = mine_safe_near(p)) >= 0) { *idx = i; return SAFE_MINE; }
    return SAFE_NONE;
}

int safe_try_open(Play *p) {
    int i = 0, k = safe_near(p, &i);
    if (k == SAFE_NONE || math_is_open()) return 0;
    g_kind = k, g_idx = i;
    math_open_safe();
    if (p->sfx->door) snd_play(p->sfx->door, 0.6f, 1.4f, 0, 0); /* (the dial clicks) */
    LOG("safe: %d/%d - a sum at level %d", k, i, math_safe_level());
    return 1;
}

void safe_try_car(Play *p, int car) {
    if (math_is_open()) return;
    g_kind = SAFE_CAR, g_idx = car;
    math_open_lock();
    if (p->sfx->door) snd_play(p->sfx->door, 0.5f, 1.6f, 0, 0); /* (he tries the handle) */
    LOG("lock: car %d - a sum at level %d", car, math_safe_level());
}

void safe_answer(Play *p, int r) {
    if (r != 1 || g_kind == SAFE_NONE) return;
    Combat *c = p->cmb;
    int gold = SAFE_GOLD;
    if (g_kind == SAFE_CAR) { /* (the world stood still meanwhile: the car is where it was) */
        if (g_idx < p->pl->nparked) p->pl->parked[g_idx].locked = 0;
        snprintf(c->msg, sizeof c->msg, "[CAR][OK] THE CAR IS UNLOCKED");
        c->msg_t = 3.0f;
        if (p->sfx->door) snd_play(p->sfx->door, 1.0f, 1.2f, 0, 0);
        LOG("lock: car %d unlocked, next level %d", g_idx, math_safe_level());
        g_kind = SAFE_NONE;
        return;
    }
    switch (g_kind) {
    case SAFE_WORLD: combat_take_chest(c, g_idx); break;
    case SAFE_MINI: combat_take_mini(c, g_idx); break;
    case SAFE_DUNGEON: gold = dungeon_safe_open(p); break;
    case SAFE_MINE: mine_safe_open(p, g_idx); break;
    }
    if (g_kind != SAFE_DUNGEON) {
        c->gold += gold;
        snprintf(c->msg, sizeof c->msg, T("[SAFE][GOLD] THE SAFE IS OPEN: +%d GOLD"), gold);
        c->msg_t = 3.0f;
    }
    if (p->sfx->door) snd_play(p->sfx->door, 1.0f, 1.0f, 0, 0);
    LOG("safe: %d/%d opened - %d gold (now %d), next level %d", g_kind, g_idx, gold, c->gold, math_safe_level());
    g_kind = SAFE_NONE;
}

const char *safe_hint(const Play *p) {
    int i = 0;
    if (safe_near(p, &i) == SAFE_NONE) return NULL;
    return "[SAFE] PRESS {X}: OPEN THE SAFE";
}
