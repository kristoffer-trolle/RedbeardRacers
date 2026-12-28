/* Test tool BRW_FIGSHEET=<dir>: photographs every minifig figure (walking cutscene figures and
 * the seated racer drivers) from the front, one .tga per figure with its name, then exits.
 * Lets the player point out figures by name ("use that one for the admirals"). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "../render/render.h"
#include "actor.h"
#include "game.h"
#include "peds.h"

static const char *k_walkers[] = {
    "menudata/circuit1/guy1", "menudata/circuit2/dummy01", "menudata/circuit3/guy1", "menudata/circuit4/guy1",
    "menudata/circuit5/guy1", "menudata/circuit7/guy1",    "menudata/circuit7/rr1",  "menudata/circuit7/vv",
    "menudata/winrrcar/guy1", "menudata/winvvcar/guy1",    "menudata/wincar/guy1",   "menudata/c_award2/guy1",
    "menudata/c_award4/guy1", "menudata/c_award1/guy1",    "menudata/c_award3/guy1", "menudata/singrace/guy1",
    "menudata/circuit6/guy02",
};
static const char *k_drivers[] = {"ad", "al", "ap", "bb", "bj", "bk", "cc", "cr", "gb", "gm", "gs", "il",
                                  "jt", "kk", "nh", "pm", "rh", "rk", "rr", "sb", "tc", "vb", "vv", "ww"};

static void shoot(const char *dir, const char *name, int idx, const Model *m, const Mat4 *bones, int nb, f32 cy, f32 dist, Actor *act) {
    int sw, sh;
    plat_size(&sw, &sh);
    r_resize(sw, sh);
    Mat4 proj = m4_perspective(0.7f, (f32)sw / (f32)(sh ? sh : 1), 0.5f, 500.0f);
    Mat4 view = m4_look_at(v3(dist, cy + dist * 0.15f, dist * 0.35f), v3(0, cy, 0), v3(0, 1, 0));
    r_frame_begin(&proj, &view, 0x8ec5f0, 1000.0f, 0.0f);
    Mat4 id = m4_identity();
    if (act)
        actor_draw(act);
    else
        r_draw_skinned(m, &id, bones, nb);
    r_begin_2d(sw, sh);
    f32 sc = (f32)MAX(2, sh / 240);
    char cap[96];
    snprintf(cap, sizeof cap, "%s", strstr(name, "__") ? strstr(name, "__") + 2 : name); /* (groupsheet: the label only) */
    for (char *c = cap; *c; c++)
        if (*c == '_') *c = ' ';
    font_draw_shadow(cap, 8 * sc, 6 * sc, sc * 1.5f, 0xffffffff);
    r_end_2d();
    r_frame_end();
    char path[300];
    snprintf(path, sizeof path, "%s/%02d_%s.tga", dir, idx, name);
    for (char *p = path + strlen(dir) + 1; *p; p++)
        if (*p == '/') *p = '_';
    r_screenshot(path, sw, sh);
    plat_swap();
}

int figsheet_run(GameCtx *g, const char *dir) {
    Arena *a = g->mem;
    int idx = 0;
    for (int i = 0; i < (int)(sizeof k_walkers / sizeof k_walkers[0]); i++) {
        static Actor act;
        char rel[96];
        snprintf(rel, sizeof rel, "%s.brm", k_walkers[i]);
        if (!actor_init(&act, a, g->root, rel, "zz_")) continue;
        act.pos = v3(0, 0, 0);
        act.yaw = 0.35f;
        actor_animate(&act, 0.016f);
        actor_animate(&act, 0.016f);
        shoot(dir, k_walkers[i] + 9, idx++, act.model, act.bones, act.skel->nbones, 3.6f, 15.0f, NULL);
    }
    /* grafted gang figures: driver upper bodies on walking legs */
    static const char *graft[][2] = {{"menudata/circuit4/guy1.brm", "gb"}, {"menudata/circuit4/guy1.brm", "al"},
                                     {"menudata/circuit4/guy1.brm", "bj"}, {"menudata/circuit2/dummy01.brm", "il"},
                                     {"menudata/circuit2/dummy01.brm", "kk"}, {"menudata/circuit2/dummy01.brm", "tc"}};
    for (int i = 0; i < 6; i++) {
        static Actor act;
        if (!actor_init(&act, a, g->root, graft[i][0], "zz_") || !actor_graft_driver(&act, a, g->root, graft[i][1])) continue;
        act.yaw = 0.35f;
        actor_animate(&act, 0.016f);
        actor_animate(&act, 0.016f);
        char name[32];
        snprintf(name, sizeof name, "bande_%s", graft[i][1]);
        shoot(dir, name, idx++, act.model, act.bones, act.skel->nbones, 3.6f, 15.0f, &act);
    }
    for (int i = 0; i < (int)(sizeof k_drivers / sizeof k_drivers[0]); i++) {
        char rel[96], srel[96];
        snprintf(rel, sizeof rel, "gamedata/common/%spelvis.brm", k_drivers[i]);
        snprintf(srel, sizeof srel, "gamedata/common/%spelvis.brs", k_drivers[i]);
        Model *m = model_load(a, g->root, rel);
        Skeleton *s = m ? skel_load(a, g->root, srel) : NULL;
        if (!m || !s) continue;
        static BonePose pose[MAX_BONES];
        static Mat4 bones[MAX_BONES];
        skel_sample(s, skel_find_clip(s, "default"), 0.0f, pose);
        skel_world(s, pose, bones);
        char name[32];
        snprintf(name, sizeof name, "forer_%s", k_drivers[i]);
        shoot(dir, name, idx++, m, bones, s->nbones, 1.5f, 11.0f, NULL);
    }
    LOG("figsheet: %d figures in %s", idx, dir);
    return 0;
}

/* Test tool BRW_GROUPSHEET=<dir> (round 47): every figure the game really loads for its people, photographed from the front,
 * named <group>__<NN>_<label>.tga (tools/dev/groupsheet_html.py sorts them into a folder per group: admirals, pirates, Basil's
 * gang, islanders, police, Octan ...) - so the player can see which figure belongs where. Redbeard first. */
int groupsheet_run(GameCtx *g, const char *dir) {
    /* (from the arena, not static: a static Peds is 1.2 MB of the Wii's scarce MEM1 BSS, for a test tool) */
    Peds *pp = (Peds *)arena_alloc(g->mem, sizeof(Peds), 16);
    if (!pp) return 1;
    memset(pp, 0, sizeof *pp);
#define ps (*pp)
    peds_init(&ps, g->mem, g->root);
    int n = 0;
    static Actor hero;
    if (actor_init(&hero, g->mem, g->root, "menudata/circuit1/guy1.brm", "cr_")) {
        hero.yaw = 0.35f;
        hero.on_ground = 1;
        actor_animate(&hero, 0.016f);
        actor_animate(&hero, 0.016f);
        shoot(dir, "redbeard__redbeard", n++, NULL, NULL, 0, 3.6f, 15.0f, &hero);
    }
    const char *only = plat_getenv("BRW_GROUPSHEET_ONLY"); /* (only labels containing this, e.g. "skeleton") */
    const char *ys = plat_getenv("BRW_GROUPSHEET_YAW");    /* (turn them: 3.14 = from behind) */
    const char *ds = plat_getenv("BRW_GROUPSHEET_DIST");   /* (closer: e.g. 8) */
    for (int k = 0; k < ps.nkinds; k++) {
        static Actor act;
        if (only && !strstr(peds_kind_label(&ps, k), only)) continue;
        act = ps.kind[k];
        act.pos = v3(0, 0, 0);
        act.on_ground = 1;
        act.speed = 0;
        act.yaw = ys ? (f32)atof(ys) : 0.35f;
        actor_animate(&act, 0.016f);
        actor_animate(&act, 0.016f);
        char name[96];
        snprintf(name, sizeof name, "%s__%s", peds_kind_group(&ps, k), peds_kind_label(&ps, k));
        shoot(dir, name, n++, NULL, NULL, 0, ds ? 3.6f * (f32)atof(ds) / 15.0f + 1.0f : 3.6f, ds ? (f32)atof(ds) : 15.0f, &act);
    }
    LOG("groupsheet: %d figures in %s", n, dir);
    return 0;
}
#undef ps

/* Test tool BRW_ANIMSHEET=<file.tga>: Redbeard's walk (top row, 12 stop-motion frames), run (middle) and jump / idle
 * (bottom), side view - to judge the movement without a camera inside a building (round 41). */
int animsheet_run(GameCtx *g, const char *path) {
    static Actor base;
    Actor *shot = (Actor *)arena_alloc(g->mem, sizeof(Actor) * 30, 16); /* (arena: 190 KB less MEM1 BSS on the Wii) */
    if (!shot) return 1;
    const char *fig = plat_getenv("BRW_ANIMFIG"); /* (another figure: e.g. menudata/circuit7/rr1.brm) */
    if (!actor_init(&base, g->mem, g->root, fig ? fig : "menudata/circuit1/guy1.brm", "cr_")) return 1;
    if (plat_getenv("BRW_ANIMGRAFT")) actor_graft_driver(&base, g->mem, g->root, plat_getenv("BRW_ANIMGRAFT")); /* (a driver on legs) */
    int n = 0;
    const struct { f32 speed; int on_ground, frames; f32 y; } rows[3] = {{6.0f, 1, 12, 14.0f}, {27.0f, 1, 10, 7.0f}, {0.0f, 1, 6, 0.0f}};
    for (int r = 0; r < 3; r++) {
        Actor a = base;
        a.speed = rows[r].speed;
        a.on_ground = rows[r].on_ground;
        for (int k = 0; k < rows[r].frames && n < 30; k++) {
            for (int s = 0; s < 7; s++) actor_animate(&a, 1.0f / 60.0f); /* (one stop-motion frame at 8 a second) */
            if (r == 2 && k == 5) { a.on_ground = 0; actor_animate(&a, 0.2f); } /* the last one: in the air */
            shot[n] = a;
            shot[n].pos = v3(k * 5.0f, rows[r].y, 0);
            shot[n].yaw = 0;
            n++;
        }
    }
    int sw, sh;
    plat_size(&sw, &sh);
    r_resize(sw, sh);
    Mat4 proj = m4_perspective(0.7f, (f32)sw / (f32)(sh ? sh : 1), 0.5f, 500.0f);
    Mat4 view = m4_look_at(v3(27.0f, 9.0f, 62.0f), v3(27.0f, 8.5f, 0), v3(0, 1, 0));
    r_frame_begin(&proj, &view, 0x8ec5f0, 1000.0f, 0.0f);
    for (int i = 0; i < n; i++) actor_draw(&shot[i]);
    r_frame_end();
    r_screenshot(path, sw, sh);
    plat_swap();
    LOG("animsheet: %d poses -> %s", n, path);
    return 0;
}

/* Test tool BRW_PARTSHEET=<dir> (round 47b): LEGO Racers' create-a-racer parts (menudata/partdb), each one on Rocket Racer's figure
 * (the one our citizens, pirates, the skeleton, the police and the Octan people are built from): faces (all 6 expressions on our
 * own head), hair and helmets, chests, legs - and the hats, which only exist on the racers' own driver models. Named
 * NN_<part group>__<label>.tga; tools/dev/groupsheet_html.py sorts them into a folder per group. */
static void shoot_row(const char *dir, const char *name, int idx, Actor *acts, int n, f32 cy, f32 dist) {
    int sw, sh;
    plat_size(&sw, &sh);
    r_resize(sw, sh);
    Mat4 proj = m4_perspective(0.7f, (f32)sw / (f32)(sh ? sh : 1), 0.5f, 500.0f);
    Mat4 view = m4_look_at(v3(dist, cy + dist * 0.08f, 0), v3(0, cy, 0), v3(0, 1, 0));
    r_frame_begin(&proj, &view, 0x8ec5f0, 1000.0f, 0.0f);
    for (int i = 0; i < n; i++) actor_draw(&acts[i]);
    r_begin_2d(sw, sh);
    f32 sc = (f32)MAX(2, sh / 240);
    char cap[96];
    snprintf(cap, sizeof cap, "%s", strstr(name, "__") ? strstr(name, "__") + 2 : name);
    for (char *c = cap; *c; c++)
        if (*c == '_') *c = ' ';
    font_draw_shadow(cap, 8 * sc, 6 * sc, sc * 1.5f, 0xffffffff);
    r_end_2d();
    r_frame_end();
    char path[300];
    snprintf(path, sizeof path, "%s/%02d_%s.tga", dir, idx, name);
    r_screenshot(path, sw, sh);
    plat_swap();
}

static void pose_still(Actor *a, f32 z) {
    a->pos = v3(0, 0, z);
    a->yaw = 0;
    a->on_ground = 1;
    a->speed = 0;
    actor_animate(a, 0.016f);
    actor_animate(a, 0.016f);
}

int partsheet_run(GameCtx *g, const char *dir) {
    Arena *ar = g->mem;
    static Actor base;
    if (!actor_init(&base, ar, g->root, "menudata/circuit7/rr1.brm", "zz_")) return 1;
    Model *head = model_load(ar, g->root, "custom/head.brm");
    char p[96], name[96];
    int n = 0;
    static Actor row[6];
    /* faces: one picture per face, its 6 expressions side by side on our own head */
    static const char *faces[] = {"ad", "al", "ap", "bb", "bj", "bk", "cc", "cr", "gb", "gm", "gs", "il", "jt", "kk", "lg", "lh",
                                  "lm", "ls", "nh", "pm", "rh", "rk", "rr", "sb", "sk", "tc", "vb", "vv", "wc", "ww"};
    static const char *expr[] = {"dflt", "happy", "angry", "sad", "suprz", "blink"};
    for (int f = 0; f < (int)(sizeof faces / sizeof faces[0]); f++) {
        int m = 0;
        for (int e = 0; e < 6; e++) {
            snprintf(p, sizeof p, "menudata/partdb/%s_%s.brt", faces[f], expr[e]);
            u32 t = texcache_get(p);
            if (!t) continue;
            row[m] = base;
            row[m].own_tex = 0;
            actor_set_head(&row[m], head, faces[f]);
            row[m].head_tex[0] = row[m].head_tex[1] = t;
            pose_still(&row[m], (2.5f - m) * 2.3f); /* (left to right on the picture) */
            m++;
        }
        snprintf(name, sizeof name, "heads__%s%s", faces[f], !strcmp(faces[f], "lh") ? "_standard_lego_head" : ""); /* (the classic smiley) */
        if (m) shoot_row(dir, name, n++, row, m, 4.7f, 10.5f);
    }
    /* hair and helmets (rr1's helmet geometry; hair textures lie on it) */
    static const char *hair[] = {"gh_hair", "gh_hair1", "gh_hair2", "il_hair", "helmet01", "helmet02", "helmet03", "helmet2", "helmetrr", "helmetvv"};
    for (int i = 0; i < (int)(sizeof hair / sizeof hair[0]); i++) {
        row[0] = base;
        row[0].own_tex = 0;
        snprintf(p, sizeof p, "menudata/partdb/%s.brt", hair[i]);
        if (!actor_retexture(&row[0], ar, "helmetrr", p)) continue;
        actor_retexture(&row[0], ar, "rr_dflt", "menudata/partdb/lg_dflt.brt");
        pose_still(&row[0], 0);
        row[0].yaw = 0.5f;
        snprintf(name, sizeof name, "hair_and_helmets__%s", hair[i]);
        shoot_row(dir, name, n++, row, 1, 4.0f, 7.0f);
    }
    /* chests */
    static const char *chest[] = {"ad", "al", "ap", "bb", "bj", "bk", "cc", "cr", "eo", "gb", "gm", "gs", "il", "in", "jt", "kk",
                                  "mj", "mm", "nh", "pm", "rh", "rk", "rr", "sb", "tc", "tu", "vb", "vv", "ww"};
    for (int i = 0; i < (int)(sizeof chest / sizeof chest[0]); i++) {
        row[0] = base;
        row[0].own_tex = 0;
        snprintf(p, sizeof p, "menudata/partdb/%s_chst.brt", chest[i]);
        if (!actor_retexture(&row[0], ar, "rr_chst", p)) continue;
        if (head) actor_set_head(&row[0], head, "lg");
        pose_still(&row[0], 0);
        snprintf(name, sizeof name, "shirts__%s_chst", chest[i]);
        shoot_row(dir, name, n++, row, 1, 3.2f, 9.0f);
    }
    /* legs */
    static const char *legs[] = {"leg_bkbl", "leg_bkrd", "leg_blck", "leg_blue", "leg_brwn", "leg_dgbk", "leg_dgbl", "leg_dkgr", "leg_grn",
                                 "leg_ltgr", "leg_peg", "leg_red", "leg_wht", "ad_leg", "ap_leg", "kk_leg", "pm_legs", "rr_leg", "tc_leg", "vv_leg"};
    for (int i = 0; i < (int)(sizeof legs / sizeof legs[0]); i++) {
        row[0] = base;
        row[0].own_tex = 0;
        snprintf(p, sizeof p, "menudata/partdb/%s.brt", legs[i]);
        if (!actor_retexture(&row[0], ar, "rr_leg", p)) continue;
        if (head) actor_set_head(&row[0], head, "lg");
        pose_still(&row[0], 0);
        row[0].yaw = 0.35f;
        snprintf(name, sizeof name, "legs__%s", legs[i]);
        shoot_row(dir, name, n++, row, 1, 2.4f, 10.0f);
    }
    /* hats: they only exist on the racers' own (seated) driver models - the head and hat, close up */
    for (int i = 0; i < (int)(sizeof k_drivers / sizeof k_drivers[0]); i++) {
        char rel[96], srel[96];
        snprintf(rel, sizeof rel, "gamedata/common/%spelvis.brm", k_drivers[i]);
        snprintf(srel, sizeof srel, "gamedata/common/%spelvis.brs", k_drivers[i]);
        Model *m = model_load(ar, g->root, rel);
        Skeleton *s = m ? skel_load(ar, g->root, srel) : NULL;
        if (!m || !s) continue;
        static BonePose pose[MAX_BONES];
        static Mat4 bones[MAX_BONES];
        skel_sample(s, skel_find_clip(s, "default"), 0.0f, pose);
        skel_world(s, pose, bones);
        snprintf(name, sizeof name, "hats__%s", k_drivers[i]);
        shoot(dir, name, n++, m, bones, s->nbones, 2.8f, 5.5f, NULL);
    }
    /* our own bodies (round 47f, last so the IDs above stay the same): "the body" - any shirt colour, the hands always yellow */
    static const struct { u32 shirt; int print; const char *name; } body[] = {
        {0xC91A09, BODY_PLAIN, "body_plain_red"}, {0x0055BF, BODY_PLAIN, "body_plain_blue"},
        {0x1b1b1b, BODY_FIST, "body_black_fist"}, {0, BODY_RAINBOW, "body_rainbow"}};
    for (int i = 0; i < 4; i++) {
        row[0] = base;
        row[0].own_tex = 0;
        actor_retexture_tex(&row[0], ar, "rr_chst", peds_body_texture(body[i].shirt, body[i].print));
        if (head) actor_set_head(&row[0], head, "lg");
        pose_still(&row[0], 0);
        snprintf(name, sizeof name, "own_bodies__%s", body[i].name);
        shoot_row(dir, name, n++, row, 1, 3.2f, 9.0f);
    }
    /* our own legs (round 47g): Redbeard's peg leg (circuit1/guy1's legs moved onto rr1) */
    row[0] = base;
    row[0].own_tex = 0;
    if (actor_graft_legs(&row[0], ar, g->root, "menudata/circuit1/guy1.brm")) {
        if (head) actor_set_head(&row[0], head, "lg");
        pose_still(&row[0], 0);
        row[0].yaw = 0.35f;
        shoot_row(dir, "own_legs__pegleg_redbeard", n++, row, 1, 2.4f, 10.0f);
    }
    /* round 48: the imperial officer's coat (LEGO pi063-style), after the legs so the IDs above stay the same */
    row[0] = base;
    row[0].own_tex = 0;
    actor_retexture_tex(&row[0], ar, "rr_chst", peds_body_texture(0x1E50B8, BODY_IMPERIAL));
    if (head) actor_set_head(&row[0], head, "gb");
    pose_still(&row[0], 0);
    shoot_row(dir, "own_bodies__body_imperial_officer", n++, row, 1, 3.2f, 9.0f);
    /* round 50: plain red with a yellow star */
    row[0] = base;
    row[0].own_tex = 0;
    actor_retexture_tex(&row[0], ar, "rr_chst", peds_body_texture(0xC91A09, BODY_STAR));
    if (head) actor_set_head(&row[0], head, "lh");
    pose_still(&row[0], 0);
    shoot_row(dir, "own_bodies__body_red_yellow_star", n++, row, 1, 3.2f, 9.0f);
    /* round 58: the hard face (normal + blink), the black helmet with the neon-green visor (alone, and over our head),
     * the Blacktron body */
    if (head) {
        for (int b = 0; b < 2; b++) {
            row[b] = base;
            row[b].own_tex = 0;
            actor_set_head(&row[b], head, "lh");
            row[b].head_tex[0] = row[b].head_tex[1] = peds_hard_face(b);
            pose_still(&row[b], (0.5f - b) * 2.3f);
        }
        shoot_row(dir, "own_heads__hard_face", n++, row, 2, 4.7f, 10.5f);
    }
    row[0] = base;
    row[0].own_tex = 0;
    actor_retexture_tex(&row[0], ar, "helmetrr", peds_visor_helmet());
    actor_retexture(&row[0], ar, "rr_dflt", "menudata/partdb/lg_dflt.brt");
    if (head) { /* (round 58b: over our head with the hard face, the see-through visor in front) */
        actor_set_head(&row[0], head, "lh");
        row[0].head_tex[0] = row[0].head_tex[1] = peds_hard_face(0);
        row[0].helmet_over = 1.03f;
        row[0].visor = actor_visor_model(ar);
    }
    pose_still(&row[0], 0);
    row[0].yaw = 0.5f;
    shoot_row(dir, "own_helmets__black_helmet_green_visor", n++, row, 1, 4.0f, 7.0f);
    row[0] = base;
    row[0].own_tex = 0;
    actor_retexture_tex(&row[0], ar, "rr_chst", peds_body_texture(0, BODY_BLACKTRON));
    actor_retexture(&row[0], ar, "rr_leg", "menudata/partdb/leg_blck.brt");
    if (head) {
        actor_set_head(&row[0], head, "lh");
        row[0].head_tex[0] = row[0].head_tex[1] = peds_hard_face(0);
    }
    pose_still(&row[0], 0);
    shoot_row(dir, "own_bodies__body_blacktron", n++, row, 1, 3.2f, 9.0f);
    row[0].helmet_over = 1.03f; /* the whole Blacktron figure: + the helmet over the head */
    row[0].visor = actor_visor_model(ar);
    actor_retexture_tex(&row[0], ar, "helmetrr", peds_visor_helmet());
    shoot_row(dir, "own_figures__blacktron", n++, row, 1, 4.0f, 9.0f);
    row[0] = base; /* round 58: white legs with black hips (leg_bkbl recoloured) */
    row[0].own_tex = 0;
    actor_retexture_tex(&row[0], ar, "rr_leg", peds_legs_white_black());
    if (head) actor_set_head(&row[0], head, "lg");
    pose_still(&row[0], 0);
    row[0].yaw = 0.35f;
    shoot_row(dir, "own_legs__white_legs_black_hip", n++, row, 1, 2.4f, 10.0f);
    if (head) { /* round 69e: the cap (actor_cap_model) - all 6 colours side by side, then the red one (the default) close up */
        static const u32 caps[6] = {0xC81E1E, 0x1E50B8, 0x2A8A3A, 0xF2CD37, 0x222226, 0xF0F0EC};
        for (int c = 0; c < 6; c++) {
            row[c] = base;
            row[c].own_tex = 0;
            actor_set_head(&row[c], head, "lh");
            row[c].cap = actor_cap_model(ar, caps[c]);
            pose_still(&row[c], (2.5f - c) * 2.3f);
            row[c].yaw = 0.6f;
        }
        shoot_row(dir, "own_hats__cap_6_colours", n++, row, 6, 4.7f, 10.5f);
        row[0] = row[0 + 0];
        row[0].pos = v3(0, 0, 0);
        row[0].yaw = 0.6f;
        shoot_row(dir, "own_hats__cap_red", n++, row, 1, 4.6f, 5.5f);
        row[0].cap = actor_cap_model(ar, CAP_DANNEBROG); /* the Danish-flag cap (not in the shops: for something special) */
        shoot_row(dir, "own_hats__cap_danish_flag", n++, row, 1, 4.6f, 5.5f);
    }
    if (head) { /* 16-12: the white-bearded face (Ben Gunn), normal + blink */
        for (int b = 0; b < 2; b++) {
            row[b] = base;
            row[b].own_tex = 0;
            row[b].cap = NULL;
            actor_set_head(&row[b], head, "lh");
            row[b].head_tex[0] = row[b].head_tex[1] = peds_beard_face(b);
            pose_still(&row[b], (0.5f - b) * 2.3f);
            row[b].yaw = 0;
        }
        shoot_row(dir, "own_heads__white_beard", n++, row, 2, 4.7f, 10.5f);
        row[0] = base; /* ... and Ben Gunn himself: that face, body ID 60 (rh_chst), legs ID 84 (kk_leg) */
        row[0].own_tex = 0;
        row[0].cap = NULL;
        actor_retexture(&row[0], ar, "rr_chst", "menudata/partdb/rh_chst.brt");
        actor_retexture(&row[0], ar, "rr_leg", "menudata/partdb/kk_leg.brt");
        actor_set_head(&row[0], head, "lh");
        row[0].head_tex[0] = row[0].head_tex[1] = peds_beard_face(0);
        pose_still(&row[0], 0);
        row[0].yaw = 0;
        shoot_row(dir, "own_figures__ben_gunn", n++, row, 1, 3.2f, 9.0f);
    }
    if (head) { /* 24-12: the driver builder's own hats, hair and helmets (ICB_CHAR.GCB, actor_part_hat) on our head - front and back */
        static const char *parts[] = {"gh_hair", "gh_hair1", "gh_hair2", "mh_hair", "mh_hair1", "mh_hair2", "il_hair", "ch_hat", "mj_hat",
                                      "ww_hat", "mm_hat", "rh_hat", "bk_hat", "cr_hat", "bj_hat", "sb_hat", "gb_hat", "al_hat", "rk_hat",
                                      "kk_hat", "tc_hat", "pm_hat", "jt_hat", "vb_hat", "bb_hat", "ad_hat", "ap_hat", "nh_hat", "cc_hat",
                                      "helmet01", "helmet02", "helmet03", "helmet2", "helmetrr", "helmetvv"};
        for (int i = 0; i < (int)(sizeof parts / sizeof parts[0]); i++) {
            for (int b = 0; b < 2; b++) {
                row[b] = base;
                row[b].own_tex = 0;
                actor_set_head(&row[b], head, "lh");
                actor_wear_part(&row[b], ar, g->root, parts[i]);
                pose_still(&row[b], (0.5f - b) * 2.3f);
                row[b].yaw = b ? 3.14f : 0.6f;
            }
            snprintf(name, sizeof name, "builder_hats__%s", parts[i]);
            shoot_row(dir, name, n++, row, 2, 4.7f, 7.5f);
        }
    }
    if (head) { /* 26-12: the bathers' parts and the two of them; the treasure goblin's face (the clothes shop) */
        static const struct { u32 shirt; int print; const char *name; } bb[2] = {{0xC91A09, BODY_BAREARM, "own_bodies__body_red_yellow_arms"}, {0, BODY_SWIM, "own_bodies__body_swimsuit"}};
        static const struct { const char *face, *hair, *name; } bf[2] = {{"ls", "mh_hair", "own_figures__beach_man"}, {"lg", "gh_hair", "own_figures__beach_woman"}};
        row[0] = base;
        row[0].own_tex = 0;
        actor_retexture_tex(&row[0], ar, "rr_leg", peds_legs_swim());
        actor_set_head(&row[0], head, "lg");
        pose_still(&row[0], 0);
        row[0].yaw = 0.35f;
        shoot_row(dir, "own_legs__yellow_legs_red_hip", n++, row, 1, 2.4f, 10.0f);
        for (int i = 0; i < 4; i++) {
            row[0] = base;
            row[0].own_tex = 0;
            actor_retexture_tex(&row[0], ar, "rr_chst", peds_body_texture(bb[i & 1].shirt, bb[i & 1].print));
            if (bb[i & 1].print == BODY_SWIM) actor_torso_wrap(&row[0], ar, 2.75f);
            actor_set_head(&row[0], head, i < 2 ? "lg" : bf[i & 1].face);
            if (i >= 2) actor_retexture_tex(&row[0], ar, "rr_leg", peds_legs_swim()), actor_wear_part(&row[0], ar, g->root, bf[i & 1].hair);
            pose_still(&row[0], 0);
            row[0].yaw = i < 2 ? 0 : 0.35f;
            shoot_row(dir, i < 2 ? bb[i].name : bf[i & 1].name, n++, row, 1, 3.2f, 9.0f);
        }
    }
    if (head) { /* the simpleton's face, normal + blink (last: the IDs above stay the same) */
        for (int b = 0; b < 2; b++) {
            row[b] = base;
            row[b].own_tex = 0;
            actor_set_head(&row[b], head, "lh");
            row[b].head_tex[0] = row[b].head_tex[1] = peds_derp_face(b);
            pose_still(&row[b], (0.5f - b) * 2.3f);
        }
        shoot_row(dir, "own_heads__simpleton_dribbling", n++, row, 2, 4.7f, 10.5f);
    }
    LOG("partsheet: %d pictures in %s", n, dir);
    return 0;
}
