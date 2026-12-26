/* Export tool BRW_MODELSHEET=<dir>: photographs every model (models.txt) and every piece cut out of the
 * tracks (<track>/kits.txt) from four sides - front, right, back, left - into one picture per model
 * (2x2, with its name), so the player can browse what the game data holds and see which buildings only
 * have a front. BRW_MODELSHEET_FROM / _TO: only that range (index into the combined list). PC only. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "../platform/platform.h"
#include "../render/render.h"
#include "../asset/model.h"
#include "../asset/skeleton.h"
#include "game.h"
#include "carbuild.h"

#if defined(GEKKO) || defined(__3DS__) /* (consoles: a stub - it needs r_read_rgb and a big buffer) */
/* (Wii: not built - its two 2.7 MB picture buffers took 5.7 MB of MEM1, where the textures live) */
int modelsheet_run(GameCtx *g, const char *dir) { (void)g; (void)dir; return 0; }
int bricksheet_run(GameCtx *g, const char *dir) { (void)g; (void)dir; return 0; }
#else
static u8 g_view[1280 * 720 * 3], g_sheet[1280 * 720 * 3];

static int list_models(const char *root, char (*out)[96], int max) {
    int n = 0;
    char path[512], line[256];
    snprintf(path, sizeof path, "%s/models.txt", root);
    FILE *f = fopen(path, "rb");
    if (f) {
        while (n < max && fgets(line, sizeof line, f)) {
            char *e = line + strcspn(line, " \t\r\n");
            *e = 0;
            if (line[0]) snprintf(out[n++], 96, "%.95s", line);
        }
        fclose(f);
    }
    snprintf(path, sizeof path, "%s/worlds.txt", root); /* the tracks: their kits.txt (pieces cut out of the track) */
    FILE *wf = fopen(path, "rb");
    char dirs[64][64];
    int nd = 0;
    if (wf) {
        while (nd < 64 && fgets(line, sizeof line, wf)) {
            char *e = line + strcspn(line, " \t\r\n");
            *e = 0;
            char *s = strrchr(line, '/');
            if (!s) continue;
            *s = 0; /* the track's folder */
            int dup = 0;
            for (int k = 0; k < nd; k++) dup |= !strcmp(dirs[k], line);
            if (!dup) snprintf(dirs[nd++], 64, "%.63s", line);
        }
        fclose(wf);
    }
    for (int d = 0; d < nd; d++) {
        snprintf(path, sizeof path, "%s/%s/kits.txt", root, dirs[d]);
        FILE *kf = fopen(path, "rb");
        if (!kf) continue;
        while (n < max && fgets(line, sizeof line, kf)) {
            char *e = line + strcspn(line, " \t\r\n");
            *e = 0;
            if (line[0]) snprintf(out[n++], 96, "%.95s", line);
        }
        fclose(kf);
    }
    return n;
}

/* four sides of model m (bones: its pose, nb 0 = none) into g_sheet (2x2, half size), name + size on the first; returns sw, sh */
static void photo4(Model *m, const Mat4 *bones, int nb, const char *label, int *psw, int *psh) {
    static const char *side[4] = {"FRONT", "RIGHT", "BACK", "LEFT"};
        Vec3 c = v3((m->h->bmin[0] + m->h->bmax[0]) * 0.5f, (m->h->bmin[1] + m->h->bmax[1]) * 0.5f, (m->h->bmin[2] + m->h->bmax[2]) * 0.5f);
        f32 ex = m->h->bmax[0] - m->h->bmin[0], ey = m->h->bmax[1] - m->h->bmin[1], ez = m->h->bmax[2] - m->h->bmin[2];
        f32 r = 0.5f * sqrtf(ex * ex + ey * ey + ez * ez);
        if (r < 0.01f) r = 1.0f;
        int sw, sh;
        plat_size(&sw, &sh);
        if (sw > 1280) sw = 1280;
        if (sh > 720) sh = 720;
        memset(g_sheet, 0, sizeof g_sheet);
        for (int v = 0; v < 4; v++) {
            r_resize(sw, sh);
            f32 yaw = v * 1.5707963f + 0.5f, dist = r * 1.75f + 1.0f;
            Vec3 eye = v3(c.x + sinf(yaw) * dist, c.y + dist * 0.42f, c.z - cosf(yaw) * dist);
            Mat4 proj = m4_perspective(0.75f, (f32)sw / (f32)sh, dist * 0.02f, dist * 4.0f);
            Mat4 view = m4_look_at(eye, c, v3(0, 1, 0));
            r_frame_begin(&proj, &view, 0x8ec5f0, 1e6f, 1e6f + 1.0f);
            Mat4 id = m4_identity();
            if (nb) r_draw_skinned(m, &id, bones, nb);
            else r_draw_model(m, &id);
            r_begin_2d(sw, sh);
            f32 sc = (f32)MAX(2, sh / 240);
            font_draw_shadow(side[v], 8 * sc, sh - 14 * sc, sc * 1.4f, 0xffffffff);
            if (v == 0) {
                font_draw_shadow(label, 8 * sc, 6 * sc, sc * 1.2f, 0xffffffff);
                char sz[64];
                snprintf(sz, sizeof sz, "%.0f x %.0f x %.0f", ex, ey, ez);
                font_draw_shadow(sz, 8 * sc, 20 * sc, sc, 0xF2CD37ff);
            }
            r_end_2d();
            r_frame_end();
            if (!r_read_rgb(g_view, sw, sh)) { plat_swap(); continue; }
            /* half size into its quarter of the sheet (rows bottom-up like OpenGL / TGA) */
            int hw = sw / 2, hh = sh / 2, ox = (v & 1) * hw, oy = (v < 2) ? hh : 0;
            for (int y = 0; y < hh; y++)
                for (int x = 0; x < hw; x++)
                    for (int ch = 0; ch < 3; ch++) {
                        const u8 *s0 = &g_view[((y * 2) * sw + x * 2) * 3 + ch], *s1 = s0 + sw * 3;
                        g_sheet[((oy + y) * sw + ox + x) * 3 + ch] = (u8)((s0[0] + s0[3] + s1[0] + s1[3] + 2) / 4);
                    }
            plat_swap();
        }
    *psw = sw, *psh = sh;
}

static int write_tga(const char *path, int sw, int sh) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    u8 hd[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (u8)sw, (u8)(sw >> 8), (u8)sh, (u8)(sh >> 8), 24, 0};
    fwrite(hd, 1, 18, f);
    fwrite(g_sheet, 1, (size_t)(sw * sh * 3), f);
    fclose(f);
    return 1;
}

int modelsheet_run(GameCtx *g, const char *dir) {
    static char names[2000][96];
    int n = list_models(g->root, names, 2000);
    int from = plat_getenv("BRW_MODELSHEET_FROM") ? atoi(plat_getenv("BRW_MODELSHEET_FROM")) : 0;
    int to = plat_getenv("BRW_MODELSHEET_TO") ? atoi(plat_getenv("BRW_MODELSHEET_TO")) : n;
    LOG("modelsheet: %d models (doing %d..%d)", n, from, MIN(to, n) - 1);
    int done = 0;
    for (int i = from; i < n && i < to; i++) {
        Model *m = model_load(g->mem, g->root, names[i]);
        if (!m) continue;
        /* a skeleton next to it (figures, wheels): draw it in its default pose, else the parts sit at the origin */
        static Mat4 bones[MAX_BONES];
        int nb = 0;
        {
            char srel[128];
            snprintf(srel, sizeof srel, "%s", names[i]);
            char *dot = strrchr(srel, '.');
            if (dot) strcpy(dot, ".brs");
            Skeleton *s = NULL;
            char test[600];
            snprintf(test, sizeof test, "%s/%s", g->root, srel);
            FILE *tf = fopen(test, "rb");
            if (tf) { fclose(tf); s = skel_load(g->mem, g->root, srel); }
            if (s && s->nbones <= MAX_BONES) {
                static BonePose pose[MAX_BONES];
                int clip = skel_find_clip(s, "default");
                skel_sample(s, clip < 0 ? 0 : clip, 0.0f, pose);
                skel_world(s, pose, bones);
                nb = s->nbones;
            }
        }
        int sw, sh;
        photo4(m, bones, nb, names[i], &sw, &sh);
        char path[400];
        snprintf(path, sizeof path, "%s/%04d_", dir, i);
        size_t l = strlen(path);
        snprintf(path + l, sizeof path - l, "%s", names[i]);
        for (char *p = path + strlen(dir) + 1; *p; p++)
            if (*p == '/') *p = '~';
        char *dot = strrchr(path, '.');
        if (dot) strcpy(dot, ".tga");
        done += write_tga(path, sw, sh);
    }
    LOG("modelsheet: %d pictures in %s", done, dir);
    return 0;
}

/* 21-12: BRW_BRICKSHEET=<dir>: every brick of the car builder's library (menudata/piecedb/bricks.bpl - not .brm models, so not in
 * the model sheets) from four sides, <dir>/<nnn>_<name>.tga + bricks.txt (index name w d type); tools/dev/bricksheet_html.py makes the page */
int bricksheet_run(GameCtx *g, const char *dir) {
    if (!carbuild_init(g->mem, g->root)) return 1;
    char path[400];
    snprintf(path, sizeof path, "%s/bricks.txt", dir);
    FILE *lst = fopen(path, "w");
    int n = carbuild_npieces(), done = 0;
    for (int i = 0; i < n; i++) {
        size_t mk = arena_mark(g->mem);
        int w, d, type;
        const char *nm = carbuild_piece_info(i, &w, &d, &type);
        Model *m = carbuild_piece_model(g->mem, i);
        if (m) {
            char label[64];
            snprintf(label, sizeof label, "%s  (%dx%d)", nm, w, d);
            int sw, sh;
            photo4(m, NULL, 0, label, &sw, &sh);
            snprintf(path, sizeof path, "%s/%03d_%s.tga", dir, i, nm);
            done += write_tga(path, sw, sh);
            if (lst) fprintf(lst, "%d %s %d %d %x\n", i, nm, w, d, type);
        }
        arena_reset_to(g->mem, mk);
    }
    if (lst) fclose(lst);
    LOG("bricksheet: %d of %d bricks in %s", done, n, dir);
    return 0;
}
#endif /* GEKKO || __3DS__ */
