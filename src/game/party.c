/* The party house (round 72): see party.h. */
#include <math.h>
#include <string.h>

#include "party.h"
#include "builds.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"

static Model *g_cone, *g_ball, *g_disc, *g_brick;

static Model *pink_copy(Arena *a, const Model *b) { /* LEGO Racers' 2x1 power-up brick, pink */
    Model *m = (Model *)arena_alloc(a, sizeof *m, 8);
    BrmVert *v = (BrmVert *)arena_alloc(a, sizeof(BrmVert) * b->h->nverts, 32);
    if (!m || !v) return NULL;
    *m = *b;
    memcpy(v, b->verts, sizeof(BrmVert) * b->h->nverts);
    for (u32 i = 0; i < b->h->nverts; i++) {
        v[i].rgba[0] = (u8)(v[i].rgba[0] * 255 / 255);
        v[i].rgba[1] = (u8)(v[i].rgba[1] * 0x50 / 255);
        v[i].rgba[2] = (u8)(v[i].rgba[2] * 0xc0 / 255);
    }
    m->verts = v;
    m->gpu = NULL;
    r_model_upload(m, a);
    return m;
}

void party_init(Arena *a, const char *root) {
    MeshBuilder mb;
    /* a cone facing -z, z 0 = the cabinet's face: rim, cone in two steps, dust cap */
    mb_begin(&mb, a, 2.0f);
    mb_box(&mb, v3(-1.0f, -1.0f, -0.08f), v3(1.0f, 1.0f, 0.0f), 0x6a6a72);
    mb_box(&mb, v3(-0.82f, -0.82f, -0.2f), v3(0.82f, 0.82f, -0.06f), 0x26262a);
    mb_box(&mb, v3(-0.5f, -0.5f, -0.34f), v3(0.5f, 0.5f, -0.18f), 0x36363c);
    mb_box(&mb, v3(-0.22f, -0.22f, -0.46f), v3(0.22f, 0.22f, -0.3f), 0xb8b8c4);
    g_cone = mb_finish(&mb, "party cone");
    /* the disco ball: little mirror squares on a sphere, a chain up to the ceiling */
    mb_begin(&mb, a, 3.0f);
    {
        enum { SEG = 14, RING = 8 };
        for (int r = 0; r < RING; r++)
            for (int s = 0; s < SEG; s++) {
                f32 t0 = 3.14159265f * r / RING, t1 = 3.14159265f * (r + 1) / RING, p0 = 6.2831853f * s / SEG, p1 = 6.2831853f * (s + 1) / SEG;
                Vec3 a0 = v3(sinf(t0) * cosf(p0), cosf(t0), sinf(t0) * sinf(p0)), a1 = v3(sinf(t0) * cosf(p1), cosf(t0), sinf(t0) * sinf(p1));
                Vec3 b0 = v3(sinf(t1) * cosf(p0), cosf(t1), sinf(t1) * sinf(p0)), b1 = v3(sinf(t1) * cosf(p1), cosf(t1), sinf(t1) * sinf(p1));
                static const u32 mir[4] = {0xf4f4ff, 0x9a9ab0, 0xd0d0e8, 0x70708a};
                mb_quad(&mb, a0, b0, b1, a1, mir[(r * 3 + s) & 3], 1.0f);
            }
        mb_box(&mb, v3(-0.08f, 0.95f, -0.08f), v3(0.08f, 2.5f, 0.08f), 0x8a8a92);
    }
    g_ball = mb_finish(&mb, "disco ball");
    /* a record: black disc, a coloured label (flat, y 0 = top) */
    mb_begin(&mb, a, 2.0f);
    for (int s = 0; s < 12; s++) {
        f32 p0 = 6.2831853f * s / 12, p1 = 6.2831853f * (s + 1) / 12;
        mb_quad(&mb, v3(0, 0, 0), v3(cosf(p0) * 1.25f, 0, sinf(p0) * 1.25f), v3(cosf(p1) * 1.25f, 0, sinf(p1) * 1.25f), v3(0, 0, 0), 0x141416, 1.0f);
        mb_quad(&mb, v3(0, 0.02f, 0), v3(cosf(p0) * 0.4f, 0.02f, sinf(p0) * 0.4f), v3(cosf(p1) * 0.4f, 0.02f, sinf(p1) * 0.4f), v3(0, 0.02f, 0),
                s < 6 ? 0xff50c0 : 0xffe040, 1.0f);
    }
    g_disc = mb_finish(&mb, "record");
    Model *b = model_load(a, root, "gamedata/common/2brk02.brm");
    g_brick = b ? pink_copy(a, b) : NULL;
}

int party_speaker(const World *w, int brk) {
    return w->party_on && (w->brk[brk].inst == w->party_inst[0] || w->brk[brk].inst == w->party_inst[1]);
}

int party_playing(const World *w) {
    for (int k = 0; k < 2; k++)
        if (w->party_inst[k] >= 0 && !w->inst[w->party_inst[k]].hidden) return 1;
    return 0;
}

void party_update(Play *p, f32 dt) {
    (void)dt;
    World *w = p->w;
    Peds *ps = p->peds;
    Combat *c = p->cmb;
    f32 beat = builds_party_beat(p->now, p->pl->slow_k);
    ps->beat = beat;
    c->beat = beat;
    ps->dz_n = 0;
    if (w->party_on && party_playing(w) && v3_len(v3_sub(w->party_c, p->me)) < 450.0f) { /* (both speakers smashed: the party is over) */
        ps->dz_c[0] = w->party_c, ps->dz_f[0] = w->party_deck, ps->dz_r[0] = PARTY_ZONE;
        { /* (his soldiers dance only while he is at the party himself - when he leaves, they come along) */
            Vec3 hd = v3_sub(p->me, w->party_c);
            ps->dz_merc[0] = hd.x * hd.x + hd.z * hd.z < PARTY_ZONE * PARTY_ZONE && fabsf(hd.y) < 16.0f;
        }
        ps->dz_n = 1;
    }
    if (c->power == PU_SPEAKER && !p->pl->in_car && p->have_hero && c->dead_t <= 0) {
        int z = ps->dz_n++;
        ps->dz_c[z] = ps->dz_f[z] = p->pl->hero.pos, ps->dz_r[z] = PACK_ZONE * (p->pl->hero.draw_scale > 1.0f ? p->pl->hero.draw_scale : 1.0f), ps->dz_merc[z] = 0; /* (17-12: GIGA - the zone as big as he is) */
    }
    int k = builds_find(w, BUILD_SPEAKER); /* bought = he has it; lost it somehow: for sale again */
    if (k >= 0 && w->builds[k].bought != (c->pu_have[PU_SPEAKER] > 0)) builds_set(w, k, c->pu_have[PU_SPEAKER] > 0);
    if (TESTENV("BRW_LOGPARTY") && p->frame % 60 == 0) {
        int nd = 0;
        for (int i = 0; i < MAX_PEDS; i++) nd += ps->p[i].active && ps->p[i].a.dance;
        LOG("party %d: playing %d, beat %.2f, zones %d, %d dancing, hero %.0f %.1f %.0f, speaker %s, gold %d (%s)", p->frame, party_playing(w), beat, ps->dz_n, nd, p->pl->hero.pos.x, p->pl->hero.pos.y,
            p->pl->hero.pos.z, c->power == PU_SPEAKER ? "on" : c->pu_have[PU_SPEAKER] ? "had" : "no", c->gold, c->msg_t > 0 ? c->msg : "");
    }
}

void party_draw(const Play *p) {
    World *w = p->w;
    if (!w->party_on || !g_cone || v3_len(v3_sub(w->party_c, p->eye)) > 300.0f) return;
    const f32 *X = w->party_xf.m;
    Vec3 ax = v3(X[0], 0, X[2]), az = v3(X[8], 0, X[10]); /* the house's x and z */
    f32 beat = p->cmb->beat, fr = beat - floorf(beat), pulse = expf(-fr * 6.0f);
    for (int k = 0; k < 2; k++) {
        if (w->party_inst[k] < 0 || w->inst[w->party_inst[k]].hidden) continue; /* (smashed) */
        f32 hop = fr < 0.25f ? sinf(fr * 4.0f * 3.14159265f) * 0.35f : 0.0f; /* (a little hop on every beat) */
        Vec3 o = v3_add(w->party_spk[k], v3(0, hop, 0));
        f32 tilt = (((int)floorf(beat) & 1) ? 1.0f : -1.0f) * 0.03f * pulse; /* (rocks side to side) */
        Vec3 xx = v3_add(v3_scale(ax, cosf(tilt)), v3(0, sinf(tilt), 0)), yy = v3_add(v3_scale(ax, -sinf(tilt)), v3(0, cosf(tilt), 0));
        w->inst[w->party_inst[k]].xf = (Mat4){{xx.x, xx.y, xx.z, 0, yy.x, yy.y, yy.z, 0, az.x, 0, az.z, 0, o.x, o.y, o.z, 1}}; /* (the prop itself moves) */
        static const f32 cy[3] = {1.9f, 4.4f, 6.3f}, cr[3] = {1.25f, 1.25f, 0.55f};
        for (int q = 0; q < 3; q++) { /* the cones: out with the beat */
            f32 r = cr[q], out = 1.0f + (q < 2 ? 2.2f : 1.2f) * pulse;
            Vec3 cp = v3_add(o, v3_add(v3_scale(yy, cy[q]), v3_scale(az, -1.5f)));
            Mat4 mc = {{xx.x * r, xx.y * r, xx.z * r, 0, yy.x * r, yy.y * r, yy.z * r, 0, az.x * r * out, 0, az.z * r * out, 0, cp.x, cp.y, cp.z, 1}};
            r_draw_model(g_cone, &mc);
        }
    }
    { /* the disco ball turns */
        f32 a = (f32)p->now * 0.9f, ca = cosf(a) * 1.3f, sa = sinf(a) * 1.3f;
        Vec3 b = w->party_ball;
        Mat4 m = {{ca, 0, -sa, 0, 0, 1.3f, 0, 0, sa, 0, ca, 0, b.x, b.y, b.z, 1}};
        r_draw_model(g_ball, &m);
    }
    for (int k = -1; k <= 1; k += 2) { /* the records spin */
        f32 a = (f32)p->now * 3.5f * k, ca = cosf(a), sa = sinf(a);
        Vec3 d = v3_add(w->party_deck, v3_scale(ax, 2.6f * k));
        Mat4 m = {{ca, 0, -sa, 0, 0, 1, 0, 0, sa, 0, ca, 0, d.x, d.y, d.z, 1}};
        r_draw_model(g_disc, &m);
    }
    int k = builds_find(w, BUILD_SPEAKER);
    if (k >= 0 && !w->builds[k].bought && g_brick) { /* the power-up brick over its stand, spinning */
        f32 a = (f32)p->now * 1.8f, s = 2.0f, ca = cosf(a) * s, sa = sinf(a) * s;
        Vec3 q = v3_add(w->builds[k].pos, v3(0, 5.0f + 0.4f * sinf((f32)p->now * 3.0f), 0));
        Mat4 m = {{ca, 0, -sa, 0, 0, s, 0, 0, sa, 0, ca, 0, q.x, q.y, q.z, 1}};
        r_draw_model(g_brick, &m);
    }
}
