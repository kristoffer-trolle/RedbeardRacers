/* Treasures and captured pirates (trophies.h) */
#include <stdio.h>
#include <string.h>

#include "trophies.h"
#include "speech.h"
#include "save.h"
#include "../asset/meshbuild.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "lang.h"

static const char *k_tr_key[4] = {"flag treasure_crown", "flag treasure_sword", "flag treasure_hat", "flag treasure_idol"};
static const char *k_tr_msg[4] = {"[STAR][OK] THE PHARAOH'S GOLDEN CROWN!", "[SWORD][OK] THE KNIGHT'S SWORD!", "[STAR][OK] THE ADMIRAL'S HAT!",
                                  "[STAR][OK] THE MAGIC IDOL!"};
static Model *g_tr[4], *g_cage, *g_cage_open, *g_plus, *g_star, *g_sword_ic;
static Actor g_captive; /* the pirate sitting in a cage (one figure, drawn in every closed cage) */
static int g_captive_ok, g_have[4], g_synced;
static const Sound *g_thanks[6];
static int g_nthanks;

int trophies_have(int k) { return k >= 0 && k < 4 && g_have[k]; }
const Model *trophies_model(int k) { return k >= 0 && k < 4 ? g_tr[k] : NULL; }
/* 19-12: a treasure given by something else (the dungeon's wave 3 chest: the crown) - home it goes, kept in the progress file (once) */
void trophies_give(Play *p, int k, Vec3 at) {
    if (k < 0 || k >= 4 || g_have[k]) return;
    g_have[k] = 1;
    prog_set(k_tr_key[k]);
    combat_magic(p->cmb, at);
    p->cmb->msg_t = 5.0f;
    snprintf(p->cmb->msg, sizeof p->cmb->msg, "%s [HEART]+%d%% [SWORD]+%d%%", k_tr_msg[k], trophies_count() * 10, trophies_count() * 5);
    LOG("treasure %d given (%d at home)", k, trophies_count());
}
int trophies_count(void) { return g_have[0] + g_have[1] + g_have[2] + g_have[3]; }

static Model *crown_model(Arena *a) { /* a golden crown: a ring of plates with points and red stones */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 3.0f)) return NULL;
    for (int k = 0; k < 8; k++) {
        f32 an = k * 0.785398f, c = cosf(an), s = sinf(an);
        Vec3 o = v3(c * 0.9f, 0, s * 0.9f);
        mb_box(&mb, v3_add(o, v3(-0.32f, 0, -0.32f)), v3_add(o, v3(0.32f, 0.7f, 0.32f)), 0xF2CD37);
        mb_box(&mb, v3_add(o, v3(-0.14f, 0.7f, -0.14f)), v3_add(o, v3(0.14f, 1.2f, 0.14f)), 0xF2CD37);
        if (k & 1) mb_box(&mb, v3_add(o, v3(-0.16f, 0.25f, -0.16f)), v3_add(o, v3(0.16f, 0.5f, 0.16f)), 0xC91A09);
    }
    return mb_finish(&mb, "golden crown");
}
static Model *sword_model(Arena *a, f32 s) { /* the king's sword (round 41: all gold, with rubies - the dropped swords are silver) */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 4.0f * s)) return NULL;
    mb_box(&mb, v3(-1.0f * s, 0, -0.2f * s), v3(2.5f * s, 0.12f * s, 0.2f * s), 0xF2C230);          /* golden blade */
    mb_box(&mb, v3(-0.8f * s, 0.12f * s, -0.05f * s), v3(2.2f * s, 0.15f * s, 0.05f * s), 0xB8860B); /* the fuller (a darker groove) */
    mb_box(&mb, v3(2.5f * s, 0.01f * s, -0.12f * s), v3(2.8f * s, 0.11f * s, 0.12f * s), 0xFFE070);  /* the point */
    mb_box(&mb, v3(-1.25f * s, -0.06f * s, -0.95f * s), v3(-1.0f * s, 0.22f * s, 0.95f * s), 0xE0A820); /* wide cross guard */
    mb_box(&mb, v3(-1.3f * s, -0.08f * s, -1.15f * s), v3(-0.95f * s, 0.24f * s, -0.9f * s), 0xFFD84A); /* its curled ends */
    mb_box(&mb, v3(-1.3f * s, -0.08f * s, 0.9f * s), v3(-0.95f * s, 0.24f * s, 1.15f * s), 0xFFD84A);
    mb_box(&mb, v3(-1.2f * s, 0.22f * s, -0.15f * s), v3(-1.05f * s, 0.32f * s, 0.15f * s), 0xC91A09); /* a ruby in the middle */
    mb_box(&mb, v3(-2.0f * s, 0, -0.13f * s), v3(-1.25f * s, 0.12f * s, 0.13f * s), 0x8B1A1A);      /* red grip */
    mb_box(&mb, v3(-1.75f * s, -0.01f * s, -0.15f * s), v3(-1.6f * s, 0.13f * s, 0.15f * s), 0xF2C230); /* gold rings round it */
    mb_box(&mb, v3(-1.5f * s, -0.01f * s, -0.15f * s), v3(-1.35f * s, 0.13f * s, 0.15f * s), 0xF2C230);
    mb_box(&mb, v3(-2.35f * s, -0.06f * s, -0.22f * s), v3(-2.0f * s, 0.2f * s, 0.22f * s), 0xF2C230);  /* pommel */
    mb_box(&mb, v3(-2.38f * s, 0.02f * s, -0.08f * s), v3(-2.3f * s, 0.12f * s, 0.08f * s), 0xC91A09); /* with a ruby */
    return mb_finish(&mb, "the king's golden sword");
}
static Model *hat_model(Arena *a) { /* the admiral's bicorne: black, gold edge, a blue-white cockade */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 3.0f)) return NULL;
    mb_box(&mb, v3(-0.7f, 0, -0.55f), v3(0.7f, 0.6f, 0.55f), 0x1b1b1b);
    for (int k = 0; k < 5; k++) { /* the brim, rising to two points */
        f32 x0 = -1.6f + k * 0.64f, h = 0.35f + 0.18f * fabsf((f32)k - 2.0f);
        mb_box(&mb, v3(x0, 0, -0.18f), v3(x0 + 0.64f, h + 0.5f, 0.18f), 0x1b1b1b);
        mb_box(&mb, v3(x0, h + 0.5f, -0.2f), v3(x0 + 0.64f, h + 0.62f, 0.2f), 0xF2CD37);
    }
    mb_box(&mb, v3(-0.2f, 0.55f, -0.24f), v3(0.2f, 0.95f, -0.18f), 0x0055BF);
    mb_box(&mb, v3(-0.1f, 0.65f, -0.27f), v3(0.1f, 0.85f, -0.24f), 0xF4F4F4);
    return mb_finish(&mb, "admiral's hat");
}
static Model *idol_model(Arena *a) { /* the islanders' magic idol: a green stone face with gold eyes and a crown of feathers */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 3.0f)) return NULL;
    mb_box(&mb, v3(-0.6f, 0, -0.5f), v3(0.6f, 1.9f, 0.5f), 0x2f7a4a);
    mb_box(&mb, v3(-0.45f, 1.2f, -0.56f), v3(-0.12f, 1.45f, -0.5f), 0xF2CD37);
    mb_box(&mb, v3(0.12f, 1.2f, -0.56f), v3(0.45f, 1.45f, -0.5f), 0xF2CD37);
    mb_box(&mb, v3(-0.4f, 0.55f, -0.56f), v3(0.4f, 0.75f, -0.5f), 0x10301c);
    for (int k = 0; k < 5; k++) mb_box(&mb, v3(-0.55f + k * 0.25f, 1.9f, -0.08f), v3(-0.42f + k * 0.25f, 2.5f + (k & 1) * 0.2f, 0.08f), k & 1 ? 0xC91A09 : 0xF2CD37);
    return mb_finish(&mb, "magic idol");
}
static Model *cage_model(Arena *a, int open) { /* a wooden cage of bars (open: the front bars gone) */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 6.5f)) return NULL; /* (extent: the roof is at 5.6) */
    mb_box(&mb, v3(-1.6f, 0, -1.6f), v3(1.6f, 0.3f, 1.6f), 0x5a3a20);
    mb_box(&mb, v3(-1.7f, 5.3f, -1.7f), v3(1.7f, 5.6f, 1.7f), 0x5a3a20);
    for (int side = 0; side < 4; side++)
        for (int k = 0; k < 5; k++) {
            if (open && side == 0) continue;
            f32 t = -1.45f + k * 0.725f;
            f32 x = side < 2 ? t : (side == 2 ? -1.5f : 1.5f), z = side < 2 ? (side == 0 ? -1.5f : 1.5f) : t;
            mb_box(&mb, v3(x - 0.09f, 0.3f, z - 0.09f), v3(x + 0.09f, 5.3f, z + 0.09f), 0x3a2414);
        }
    return mb_finish(&mb, open ? "cage (open)" : "cage");
}

void trophies_init(Arena *a, const char *root) {
    g_tr[0] = crown_model(a);
    g_tr[1] = sword_model(a, 1.25f); /* (a bit bigger: the treasure) */
    g_tr[2] = hat_model(a);
    g_tr[3] = idol_model(a);
    g_sword_ic = sword_model(a, 0.6f);
    g_cage = cage_model(a, 0);
    g_cage_open = cage_model(a, 1);
    MeshBuilder mb;
    if (mb_begin(&mb, a, 2.0f)) { /* a plus */
        mb_box(&mb, v3(-0.6f, -0.15f, -0.1f), v3(0.6f, 0.15f, 0.1f), 0x2a9a3a);
        mb_box(&mb, v3(-0.15f, -0.6f, -0.1f), v3(0.15f, 0.6f, 0.1f), 0x2a9a3a);
        g_plus = mb_finish(&mb, "plus");
    }
    if (mb_begin(&mb, a, 2.0f)) { /* a star: two crossed squares (a chunky LEGO star) */
        mb_box(&mb, v3(-0.45f, -0.45f, -0.1f), v3(0.45f, 0.45f, 0.1f), 0xF2CD37);
        mb_quad(&mb, v3(0, -0.64f, -0.12f), v3(-0.64f, 0, -0.12f), v3(0, 0.64f, -0.12f), v3(0.64f, 0, -0.12f), 0xF2CD37, 1.0f);
        mb_quad(&mb, v3(0.64f, 0, 0.12f), v3(0, 0.64f, 0.12f), v3(-0.64f, 0, 0.12f), v3(0, -0.64f, 0.12f), 0xF2CD37, 1.0f);
        g_star = mb_finish(&mb, "star");
    }
    g_captive_ok = actor_init(&g_captive, a, root, "menudata/circuit7/rr1.brm", "zz_");
    if (g_captive_ok) {
        actor_retexture(&g_captive, a, "rr_chst", "menudata/partdb/bj_chst.brt");
        actor_retexture(&g_captive, a, "rr_leg", "menudata/partdb/leg_brwn.brt");
        actor_retexture(&g_captive, a, "helmetrr", "menudata/partdb/il_hair.brt");
        actor_set_head(&g_captive, actor_head_model(a, root), "bj");
    }
    g_nthanks = 0;
    for (int i = 0; i < 6; i++) {
        char p[64];
        snprintf(p, sizeof p, "voices_tts/frd_%d.bra", i);
        const Sound *s = snd_load(a, root, p);
        if (!s) break;
        g_thanks[g_nthanks++] = s;
    }
    g_synced = 0;
}

int trophies_near_cage(const World *w, Vec3 p) {
    for (int k = 0; k < w->ncage; k++) {
        Vec3 d = v3_sub(w->cage[k], p);
        if (!w->cage_freed[k] && d.x * d.x + d.z * d.z < 4.6f * 4.6f && fabsf(d.y) < 3.0f) return k;
    }
    return -1;
}

void trophies_update(Play *p, int use, f32 dt) {
    World *w = p->w;
    Combat *cmb = p->cmb;
    (void)dt;
    if (!g_synced) { /* what the save file says is done already */
        g_synced = 1;
        for (int k = 0; k < 4; k++) g_have[k] = prog_has(k_tr_key[k]);
        for (int k = 0; k < w->ncage; k++) {
            char key[32];
            snprintf(key, sizeof key, "flag cage_%d", k);
            w->cage_freed[k] = (u8)prog_has(key);
        }
        if (TESTENV("BRW_TROPHIES")) for (int k = 0; k < 4; k++) g_have[k] = 1; /* test: all four on the table */
        LOG("trophies: %d treasures at home, %d cages", trophies_count(), w->ncage);
    }
    p->peds->dmg_mul = 1.0f + 0.05f * (f32)trophies_count(); /* round 41: each treasure +5 % damage ... */
    p->peds->hp_mul = p->cmb->hp_mul = 1.0f + 0.1f * (f32)trophies_count(); /* ... and +10 % health (Redbeard and his pirates) */
    if (!p->have_hero || p->pl->in_car) return;
    Vec3 me = p->pl->hero.pos;
    for (int k = 0; k < 4; k++) { /* a treasure: picked up, it goes home to the table */
        Vec3 d = v3_sub(w->treasure_at[k], me);
        if (g_have[k] || w->treasure_at[k].y == 0 || d.x * d.x + d.z * d.z > 2.6f * 2.6f || fabsf(d.y) > 3.0f) continue;
        g_have[k] = 1;
        prog_set(k_tr_key[k]);
        combat_magic(cmb, v3_add(w->treasure_at[k], v3(0, 1.5f, 0)));
        cmb->msg_t = 4.0f;
        snprintf(cmb->msg, sizeof cmb->msg, "%s [HEART]+%d%% [SWORD]+%d%%", k_tr_msg[k], trophies_count() * 10, trophies_count() * 5); /* (health, damage) */
        if (p->sfx->coin) snd_play(p->sfx->coin, 1.0f, 0.7f, 0, 0);
        LOG("treasure %d taken (%d at home)", k, trophies_count());
    }
    int c = use ? trophies_near_cage(w, me) : -1;
    if (c >= 0) { /* let him out: thanks, and home he runs */
        char key[32];
        snprintf(key, sizeof key, "flag cage_%d", c);
        w->cage_freed[c] = 1;
        prog_set(key);
        int s = peds_spawn_freed(p->peds, v3_add(w->cage[c], v3(0, 0, -1.2f)), w->pirate_home); /* (by the open front: out he walks) */
        if (s >= 0 && g_nthanks) {
            speech_say(p->sfx, g_thanks[c % g_nthanks], 3.6f, 1.0f, 0, s, 1); /* his thanks go first */
        }
        int n = 0;
        for (int k = 0; k < w->ncage; k++) n += w->cage_freed[k];
        cmb->msg_t = 4.0f;
        snprintf(cmb->msg, sizeof cmb->msg, T("[PIRATE][OK] PIRATE FREED! (%d OF %d)"), n, w->ncage);
        LOG("cage %d opened (%d of %d)", c, n, w->ncage);
    }
}

static void draw_at(const Model *m, Vec3 p, f32 yaw, f32 sc) {
    if (!m) return;
    f32 c = cosf(yaw) * sc, s = sinf(yaw) * sc;
    Mat4 x = {{c, 0, -s, 0, 0, sc, 0, 0, s, 0, c, 0, p.x, p.y, p.z, 1}};
    r_draw_model(m, &x);
}

void trophies_draw(const Play *p, f32 dt) {
    const World *w = p->w;
    Vec3 eye = p->eye;
    f32 t = (f32)p->now;
    for (int k = 0; k < 4; k++) { /* in the enemies' places, turning, with the yellow arrow */
        if (g_have[k] || w->treasure_at[k].y == 0 || v3_len(v3_sub(w->treasure_at[k], eye)) > 260.0f) continue;
        draw_at(g_tr[k], v3_add(w->treasure_at[k], v3(0, 0.6f + 0.25f * sinf(t * 2.2f), 0)), t * 1.2f, 1.0f);
        combat_marker(v3_add(w->treasure_at[k], v3(0, 2.6f, 0)), t);
    }
    if (w->table_c.y != 0 && v3_len(v3_sub(w->table_c, eye)) < 260.0f) { /* at home on the table, and the bonus over it */
        f32 ya = w->table_yaw, ca = cosf(ya), sa = -sinf(ya);
        for (int k = 0; k < 4; k++) {
            if (!g_have[k]) continue;
            f32 u = -4.5f + k * 3.0f;
            draw_at(g_tr[k], v3(w->table_c.x + ca * u, w->table_c.y + 2.75f, w->table_c.z + sa * u), ya + (k == 1 ? 0.0f : 3.14159f), 0.8f);
        }
        int n = trophies_count();
        if (n) { /* sword + plus + a star per treasure, turned to the camera */
            Vec3 d = v3_sub(w->table_c, eye);
            f32 fy = atan2f(d.x, d.z) + 1.5707963f;
            f32 fc = cosf(fy), fs = -sinf(fy), y = w->table_c.y + 8.4f + 0.15f * sinf(t * 2.0f);
            f32 x0 = -1.6f * (f32)(n + 2) * 0.5f;
            Mat4 m = {{0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}; /* the sword standing up */
            Vec3 ps = v3(w->table_c.x + fc * x0, y, w->table_c.z + fs * x0);
            f32 cy = cosf(fy), sy = sinf(fy);
            Mat4 r = {{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, ps.x, ps.y, ps.z, 1}};
            Mat4 rs = m4_mul(&r, &m);
            if (g_sword_ic) r_draw_model(g_sword_ic, &rs);
            draw_at(g_plus, v3(w->table_c.x + fc * (x0 + 1.6f), y, w->table_c.z + fs * (x0 + 1.6f)), fy, 1.0f);
            for (int k = 0; k < n; k++) {
                f32 u = x0 + 3.2f + k * 1.6f;
                draw_at(g_star, v3(w->table_c.x + fc * u, y, w->table_c.z + fs * u), fy, 1.0f);
            }
        }
    }
    for (int k = 0; k < w->ncage; k++) { /* the cages: closed with a pirate inside (waving for help), or empty and open */
        Vec3 d = v3_sub(w->cage[k], eye);
        if (v3_dot(d, d) > 240.0f * 240.0f) continue;
        draw_at(w->cage_freed[k] ? g_cage_open : g_cage, w->cage[k], 0, 1.3f); /* (CAGE_S in worldgen: room to get out) */
        if (w->cage_freed[k] || !g_captive_ok) continue;
        g_captive.pos = v3_add(w->cage[k], v3(0, 0.3f, 0));
        g_captive.yaw = 1.5707963f + 0.3f * sinf(t * 0.7f + k);
        g_captive.cheer = 0.5f + 0.5f * sinf(t * 4.0f + k);
        actor_animate(&g_captive, dt);
        actor_draw(&g_captive);
        if (v3_dot(d, d) < 120.0f * 120.0f) combat_marker(v3_add(w->cage[k], v3(0, 8.0f, 0)), t);
    }
}
