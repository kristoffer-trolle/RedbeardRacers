/* Treasures and captured pirates (trophies.h) */
#include <stdio.h>
#include <string.h>

#include "trophies.h"
#include "../asset/shapes.h"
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
    for (int k = 0; k < 16; k++) { /* a round band, eight points with a ball on each, red stones between them */
        f32 a0 = 0.39269908f * k, a1 = a0 + 0.39269908f, c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        f32 h0 = (k & 1) ? 1.25f : 0.55f, h1 = (k & 1) ? 0.55f : 1.25f, r0 = (k & 1) ? 1.18f : 1.02f, r1 = (k & 1) ? 1.02f : 1.18f;
        mb_quad(&mb, v3(c0, 0, s0), v3(c0 * r0, h0, s0 * r0), v3(c1 * r1, h1, s1 * r1), v3(c1, 0, s1), 0xD9A52B, 0.9f + 0.1f * c0);
        mb_quad(&mb, v3(c1, 0, s1), v3(c1 * r1, h1, s1 * r1), v3(c0 * r0, h0, s0 * r0), v3(c0, 0, s0), 0xB07C20, 0.9f);
        mb_quad(&mb, v3(c0 * 1.07f, 0, s0 * 1.07f), v3(c0 * 1.07f, 0.2f, s0 * 1.07f), v3(c1 * 1.07f, 0.2f, s1 * 1.07f), v3(c1 * 1.07f, 0, s1 * 1.07f), 0xF0C850, 1.0f);
        if (k & 1) sh_ball(&mb, v3(c0 * 1.2f, 1.3f, s0 * 1.2f), 0.12f, 0.12f, 6, 0xF0C850);
        else sh_ball(&mb, v3(c0 * 1.03f, 0.38f, s0 * 1.03f), 0.11f, 0.14f, 6, 0xA8261C);
    }
    return mb_finish(&mb, "golden crown");
}
static Model *sword_model(Arena *a, f32 s) { /* the king's sword (round 41: all gold, with rubies - the dropped swords are silver) */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 4.0f * s)) return NULL;
    const f32 bl[5][2] = {{-1.05f * s, -0.22f * s}, {2.3f * s, -0.17f * s}, {2.8f * s, 0}, {2.3f * s, 0.17f * s}, {-1.05f * s, 0.22f * s}};
    const f32 fu[4][2] = {{-1.0f * s, -0.06f * s}, {2.0f * s, -0.03f * s}, {2.0f * s, 0.03f * s}, {-1.0f * s, 0.06f * s}};
    const f32 y = 0.06f * s;
    sh_prof(&mb, bl, 5, 0.01f * s, 0.11f * s, 0xE0B440, 1); /* golden blade, its groove */
    sh_prof(&mb, fu, 4, 0.0f, 0.13f * s, 0xA87820, 1);
    for (int d = -1; d <= 1; d += 2) { /* a wide guard bent forward, curled ends */
        sh_rod(&mb, v3(-1.12f * s, y, 0), v3(-0.95f * s, y, 0.95f * s * d), 0.15f * s, 0.09f * s, 7, 0xD9A52B, 0);
        sh_ball(&mb, v3(-0.92f * s, y, 1.0f * s * d), 0.16f * s, 0.16f * s, 7, 0xF0C850);
    }
    sh_ball(&mb, v3(-1.12f * s, y + 0.1f * s, 0), 0.13f * s, 0.12f * s, 7, 0xA8261C); /* a ruby in the middle */
    sh_rod(&mb, v3(-1.12f * s, y, 0), v3(-2.05f * s, y, 0), 0.11f * s, 0.13f * s, 7, 0x7A2018, 0); /* red grip, gold rings round it */
    for (int k = 0; k < 3; k++) sh_rod(&mb, v3((-1.4f - 0.24f * k) * s, y, 0), v3((-1.47f - 0.24f * k) * s, y, 0), 0.15f * s, 0.15f * s, 7, 0xD9A52B, 1);
    sh_ball(&mb, v3(-2.15f * s, y, 0), 0.2f * s, 0.2f * s, 8, 0xF0C850); /* pommel, with a ruby */
    sh_ball(&mb, v3(-2.32f * s, y, 0), 0.09f * s, 0.09f * s, 6, 0xA8261C);
    return mb_finish(&mb, "the king's golden sword");
}
static Model *hat_model(Arena *a) { /* the admiral's bicorne: black, gold edge, a blue-white cockade */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 3.0f)) return NULL;
    static const f32 br[7][2] = {{-1.0f, 0}, {1.0f, 0}, {1.7f, 0.5f}, {1.0f, 0.98f}, {0, 1.2f}, {-1.0f, 0.98f}, {-1.7f, 0.5f}};
    f32 ed[7][2];
    for (int k = 0; k < 7; k++) ed[k][0] = br[k][0] * 1.04f, ed[k][1] = br[k][1] * 1.09f;
    sh_turn(&mb, v3(0, 0, 0), 9, 0.72f, 0.62f, 0.5f, 0x232325, 0), sh_turn(&mb, v3(0, 0.5f, 0), 9, 0.62f, 0.3f, 0.25f, 0x232325, 1);
    sh_prof(&mb, br, 7, -0.3f, -0.12f, 0x232325, 0), sh_prof(&mb, br, 7, 0.12f, 0.3f, 0x232325, 0); /* the brim, turned up in front and behind */
    sh_prof(&mb, ed, 7, -0.24f, -0.18f, 0xD9A52B, 0), sh_prof(&mb, ed, 7, 0.18f, 0.24f, 0xD9A52B, 0); /* gold edges */
    sh_rod(&mb, v3(0, 0.7f, -0.3f), v3(0, 0.7f, -0.35f), 0.26f, 0.26f, 9, 0x24508C, 0);
    sh_rod(&mb, v3(0, 0.7f, -0.35f), v3(0, 0.7f, -0.39f), 0.13f, 0.13f, 8, 0xE8E6DC, 0);
    return mb_finish(&mb, "admiral's hat");
}
static Model *idol_model(Arena *a) { /* the islanders' magic idol: a green stone face with gold eyes and a crown of feathers */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 3.0f)) return NULL;
    sh_turn(&mb, v3(0, 0, 0), 8, 0.78f, 0.7f, 0.22f, 0x6E706A, 1); /* a foot of stone, a round-bellied figure */
    sh_turn(&mb, v3(0, 0.22f, 0), 8, 0.5f, 0.64f, 0.5f, 0x357050, 0);
    sh_turn(&mb, v3(0, 0.72f, 0), 8, 0.64f, 0.56f, 0.4f, 0x3E7E5A, 0);
    sh_turn(&mb, v3(0, 1.12f, 0), 8, 0.62f, 0.6f, 0.62f, 0x357050, 0);
    sh_turn(&mb, v3(0, 1.74f, 0), 8, 0.6f, 0.4f, 0.2f, 0x3E7E5A, 1);
    for (int d = -1; d <= 1; d += 2) {
        sh_rod(&mb, v3(0.24f * d, 1.46f, -0.5f), v3(0.24f * d, 1.46f, -0.64f), 0.17f, 0.15f, 8, 0xD9A52B, 0); /* gold eyes */
        sh_rod(&mb, v3(0.24f * d, 1.46f, -0.64f), v3(0.24f * d, 1.46f, -0.66f), 0.06f, 0.06f, 6, 0x10241A, 0);
        sh_rod(&mb, v3(0.62f * d, 0.95f, -0.05f), v3(0.2f * d, 0.6f, -0.62f), 0.13f, 0.1f, 6, 0x3E7E5A, 0); /* arms on its belly */
        sh_rod(&mb, v3(0.58f * d, 1.35f, 0), v3(0.74f * d, 1.35f, 0), 0.16f, 0.12f, 6, 0xD9A52B, 0); /* ear rings */
    }
    sh_rod(&mb, v3(0, 1.5f, -0.52f), v3(0, 1.26f, -0.7f), 0.08f, 0.12f, 5, 0x3E7E5A, 1); /* nose */
    mb_box(&mb, v3(-0.34f, 1.06f, -0.62f), v3(0.34f, 1.18f, -0.5f), 0x10241A);
    for (int k = 0; k < 5; k++) { /* feathers, fanned */
        f32 t = -0.7f + 0.35f * k, l = 0.95f - 0.1f * fabsf((f32)k - 2.0f), c = sinf(t), h = cosf(t), w = 0.13f;
        const f32 f[5][2] = {{c * 0.2f, 1.8f + h * 0.05f}, {c * l * 0.7f + h * w, 1.85f + h * l * 0.7f - c * w}, {c * l, 1.9f + h * l}, {c * l * 0.7f - h * w, 1.85f + h * l * 0.7f + c * w}, {c * 0.2f - 0.01f, 1.8f + h * 0.05f}};
        sh_prof(&mb, f, 4, -0.03f, 0.03f, k & 1 ? 0xA8261C : 0xD9A52B, 0);
    }
    return mb_finish(&mb, "magic idol");
}
static Model *cage_model(Arena *a, int open) { /* a wooden cage of bars (open: the front bars gone) */
    MeshBuilder mb;
    if (!mb_begin(&mb, a, 6.5f)) return NULL; /* (extent: the roof is at 5.6) */
    for (int k = 0; k < 4; k++) { /* a floor and a roof of boards, logs round their edges, corner posts */
        f32 x = -1.6f + 0.8f * k, cx = (k & 1) ? 1.55f : -1.55f, cz = (k & 2) ? 1.55f : -1.55f;
        mb_box(&mb, v3(x + 0.02f, 0, -1.6f), v3(x + 0.78f, 0.28f, 1.6f), k & 1 ? 0x5E3F26 : 0x6E4A2C);
        mb_box(&mb, v3(x + 0.02f, 5.35f, -1.6f), v3(x + 0.78f, 5.55f, 1.6f), k & 1 ? 0x5E3F26 : 0x6E4A2C);
        sh_turn(&mb, v3(cx, 0, cz), 7, 0.17f, 0.15f, 5.9f, 0x4E3520, 1);
    }
    for (int h = 0; h < 2; h++)
        for (int d = -1; d <= 1; d += 2) {
            f32 y = h ? 5.45f : 0.2f;
            sh_rod(&mb, v3(-1.85f, y, 1.6f * d), v3(1.85f, y, 1.6f * d), 0.17f, 0.17f, 6, 0x744C28, 1);
            sh_rod(&mb, v3(1.6f * d, y + 0.12f, -1.85f), v3(1.6f * d, y + 0.12f, 1.85f), 0.17f, 0.17f, 6, 0x744C28, 1);
        }
    for (int side = 0; side < 4; side++)
        for (int k = 0; k < 5; k++) {
            if (open && side == 0) continue;
            f32 t = -1.45f + k * 0.725f;
            f32 x = side < 2 ? t : (side == 2 ? -1.5f : 1.5f), z = side < 2 ? (side == 0 ? -1.5f : 1.5f) : t;
            if (k & 3) sh_rod(&mb, v3(x, 0.25f, z), v3(x, 5.4f, z), 0.1f, 0.08f, 5, 0x4E3520, 0); /* (the outermost: the corner posts) */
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
        for (int k = 0; k < 10; k++) {
            f32 a0 = 1.5707963f + 0.62831853f * k, a1 = a0 + 0.62831853f, r0 = (k & 1) ? 0.3f : 0.68f, r1 = (k & 1) ? 0.68f : 0.3f;
            Vec3 p = v3(cosf(a0) * r0, sinf(a0) * r0, 0), q = v3(cosf(a1) * r1, sinf(a1) * r1, 0);
            mb_quad(&mb, v3(0, 0, 0.18f), p, q, v3(0, 0, 0.18f), 0xD9A52B, (k & 1) ? 1.0f : 0.82f); /* (its middle raised) */
            mb_quad(&mb, v3(0, 0, -0.18f), q, p, v3(0, 0, -0.18f), 0xD9A52B, (k & 1) ? 0.82f : 1.0f);
        }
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
