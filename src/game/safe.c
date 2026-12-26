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

static void body(MeshBuilder *mb) { /* (front = +x: yaw_matrix turns +x to the heading) */
    mb_box(mb, v3(-1.0f, 0.18f, -1.1f), v3(1.0f, 2.6f, 1.1f), 0x5a6068);   /* the steel box */
    mb_box(mb, v3(-1.05f, 2.45f, -1.15f), v3(1.05f, 2.62f, 1.15f), 0x41464d); /* its lid edge */
    mb_box(mb, v3(-1.04f, 2.3f, -1.14f), v3(1.04f, 2.38f, 1.14f), 0xF2CD37); /* a gold band */
    for (int k = 0; k < 4; k++) /* little feet */
        mb_box(mb, v3((k & 1) ? 0.6f : -0.9f, 0.0f, (k & 2) ? 0.7f : -1.0f), v3((k & 1) ? 0.9f : -0.6f, 0.2f, (k & 2) ? 1.0f : -0.7f), 0x26292d);
}

void safe_init(Arena *a) {
    MeshBuilder mb;
    if (mb_begin(&mb, a, 3.0f)) { /* closed: the door, a gold dial, a silver handle, the hinges */
        body(&mb);
        mb_box(&mb, v3(1.0f, 0.4f, -0.9f), v3(1.14f, 2.2f, 0.9f), 0x7a8189);
        mb_box(&mb, v3(1.14f, 1.15f, -0.32f), v3(1.24f, 1.75f, 0.28f), 0xF2CD37);
        mb_box(&mb, v3(1.24f, 1.38f, -0.1f), v3(1.34f, 1.52f, 0.06f), 0x8a6a10);
        mb_box(&mb, v3(1.14f, 0.85f, 0.45f), v3(1.32f, 1.05f, 0.75f), 0xd0d4d8);
        mb_box(&mb, v3(1.0f, 0.6f, -1.0f), v3(1.12f, 0.85f, -0.88f), 0x26292d);
        mb_box(&mb, v3(1.0f, 1.75f, -1.0f), v3(1.12f, 2.0f, -0.88f), 0x26292d);
        g_closed = mb_finish(&mb, "safe");
    }
    if (mb_begin(&mb, a, 3.2f)) { /* open: dark and empty inside, the door swung out to the side */
        body(&mb);
        mb_box(&mb, v3(0.99f, 0.4f, -0.9f), v3(1.01f, 2.2f, 0.9f), 0x121212);
        mb_box(&mb, v3(1.0f, 0.4f, -1.06f), v3(2.8f, 2.2f, -0.92f), 0x7a8189);
        mb_box(&mb, v3(2.2f, 1.15f, -1.16f), v3(2.8f, 1.75f, -1.06f), 0xF2CD37);
        g_open = mb_finish(&mb, "safe open");
    }
}

void safe_draw(Vec3 p, f32 yaw, f32 s, int open) {
    const Model *m = open ? g_open : g_closed;
    if (!m) return;
    f32 c = cosf(yaw) * s, n = sinf(yaw) * s;
    Mat4 x = {{c, 0, -n, 0, 0, s, 0, 0, n, 0, c, 0, p.x, p.y, p.z, 1}};
    r_draw_model(m, &x);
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

void safe_answer(Play *p, int r) {
    if (r != 1 || g_kind == SAFE_NONE) return;
    Combat *c = p->cmb;
    int gold = SAFE_GOLD;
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
