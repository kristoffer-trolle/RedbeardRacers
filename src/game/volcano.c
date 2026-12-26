/* The volcano erupts every 20 s: a few big bangs over the crater lake, heard far away. */
#include "volcano.h"
#include "atmos.h"
#include "../asset/meshbuild.h"
#include "../render/render.h"

#define FALL_PERIOD 14.0f /* seconds for a fall to sweep over and back */
#define FALL_R 1.4f       /* half width of the stream */

static Model *g_fall; /* a thin glowing column, 1 high (scaled to the arch) */

void volcano_init(Arena *a) {
    MeshBuilder mb;
    g_fall = NULL;
    if (mb_begin(&mb, a, 4.0f)) {
        mb_box(&mb, v3(-FALL_R, 0, -FALL_R), v3(FALL_R, 1.0f, FALL_R), 0xffa030);
        mb_box(&mb, v3(-3.2f, 0, -3.2f), v3(3.2f, 0.012f, 3.2f), 0xff6010); /* the splash on the road */
        g_fall = mb_finish(&mb, "lava fall");
    }
}

static Vec3 fall_pos(const World *w, int k, double now) {
    f32 s = sinf((f32)(now * 6.2831853 / FALL_PERIOD) + (f32)k * 2.2f); /* (the two out of step) */
    return v3_add(w->lfall[k], v3_scale(w->lfall_side[k], s * 10.5f)); /* from one lane over to the other */
}

int volcano_fall_hit(const World *w, double now, Vec3 p, f32 r) {
    for (int k = 0; k < w->nlfall; k++) {
        Vec3 c = fall_pos(w, k, now), d = v3_sub(p, c);
        if (d.x * d.x + d.z * d.z < (r + FALL_R) * (r + FALL_R) && p.y > c.y - 3.0f && p.y < c.y + w->lfall_h) return 1;
    }
    return 0;
}

void volcano_draw(const Play *p) {
    const World *w = p->w;
    for (int k = 0; k < w->nlfall && g_fall; k++) {
        Vec3 c = fall_pos(w, k, p->now), d = v3_sub(c, p->eye);
        if (v3_dot(d, d) > 400.0f * 400.0f) continue;
        f32 wob = 1.0f + 0.08f * sinf((f32)p->now * 9.0f + k); /* (it ripples) */
        Mat4 m = {{wob, 0, 0, 0, 0, w->lfall_h, 0, 0, 0, 0, wob, 0, c.x, c.y, c.z, 1}};
        r_draw_model(g_fall, &m);
        atmos_glow(v3_add(c, v3(0, 1.5f, 0)), 5.0f, 1.0f);
    }
}

void volcano_update(Play *p, f32 dt) {
    World *w = p->w;
    Combat *cmb = p->cmb;
    Sfx *sx = p->sfx;
    Vec3 me = p->me;
    for (int i = 0; i < MAX_PEDS && w->nlfall; i++) { /* the lava falls burn anyone walking (or flying) into them */
        Ped *pd = &p->peds->p[i];
        if (!pd->active || pd->state == PED_DEAD || pd->riding || pd->merc) continue; /* (round 69: mercs are safe from lava) */
        if (volcano_fall_hit(w, p->now, pd->a.pos, 0.8f)) {
            peds_npc_src = 1;
            peds_hurt(p->peds, i, 99, v3(0, 0, 0), 4.0f);
            peds_npc_src = 0;
            combat_explode_big(cmb, v3_add(pd->a.pos, v3(0, 1.5f, 0)), 0.35f); /* (a little burst of fire) */
        }
    }
    for (int k = 0; k < p->traffic->n && w->nlfall; k++) { /* and the cars that drive into one go up */
        TrafficCar *tc = &p->traffic->cars[k];
        if (tc->active && tc->hp > 0 && volcano_fall_hit(w, p->now, tc->pos, 2.6f)) tc->hp = 0;
    }
    if (w->lava_r > 0) { /* the volcano erupts every 20 s: a few big bangs over the crater, heard far away */
        static f32 vol_t = 15.0f, burst_t[4];
        vol_t += dt;
        if (vol_t >= 20.0f) {
            vol_t = 0;
            for (int k = 0; k < 4; k++) burst_t[k] = 0.05f + k * play_rnd(0.25f, 0.45f);
        }
        for (int k = 0; k < 4; k++) {
            if (burst_t[k] <= 0) continue;
            burst_t[k] -= dt;
            if (burst_t[k] > 0) continue;
            Vec3 p = v3_add(w->lava_c, v3(play_rnd(-12.0f, 12.0f), 6.0f + k * 7.0f, play_rnd(-12.0f, 12.0f)));
            combat_explode_big(cmb, p, k == 0 ? 3.0f : play_rnd(1.4f, 2.4f));
            f32 dl = v3_len(v3_sub(p, me));
            if (sx->boom && dl < 900.0f) snd_play(sx->boom, 1.0f * (1.0f - dl / 900.0f), k == 0 ? 0.5f : 0.7f, 0, 0);
        }
    }
}
