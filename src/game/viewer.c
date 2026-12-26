/* Model viewer / stress test (BRW_MODE=viewer).
 * Loads every ripped model listed in <data>/models.txt.
 *   Left/Right (d-pad): previous/next model     G / R: gallery of all models
 *   WASD / stick: orbit + zoom                   Esc / Home: quit */
#include <stdlib.h>
#include <string.h>

#include "../asset/model.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "game.h"
#include "../asset/skeleton.h"

#define MAX_MODELS 1024

static Arena *g_mem;
static Model *g_models[MAX_MODELS];
static int g_count;

static void load_all(const char *root) {
    char path[256];
    const char *list_override = plat_getenv("BRW_MODEL_LIST"); /* test: other list file in root */
    snprintf(path, sizeof path, "%s/%s", root, list_override ? list_override : "models.txt");
    size_t mark = arena_mark(g_mem), size = 0;
    char *list = (char *)arena_load_file(g_mem, path, &size);
    if (!list) {
        LOG("no %s - run tools/ripper/rip.py first", path);
        return;
    }
    /* copy names out before the list buffer is reused */
    static char names[MAX_MODELS][64];
    int n = 0;
    for (char *s = list, *end = list + size; s < end && n < MAX_MODELS;) {
        char *e = s;
        while (e < end && *e != '\n' && *e != '\r') e++;
        if (e - s > 0 && e - s < 64) {
            memcpy(names[n], s, (size_t)(e - s));
            names[n][e - s] = 0;
            n++;
        }
        s = e + 1;
    }
    arena_reset_to(g_mem, mark);
    double t0 = plat_time();
    for (int i = 0; i < n; i++) {
        Model *m = model_load(g_mem, root, names[i]);
        if (m) g_models[g_count++] = m;
    }
    LOG("loaded %d models in %.0f ms, memory %u KB / %u KB", g_count, (plat_time() - t0) * 1000.0,
        (unsigned)(g_mem->used >> 10), (unsigned)(g_mem->size >> 10));
}

int viewer_run(GameCtx *g) {
    g_mem = g->mem;
    int w, h;
    load_all(g->root);

    Input in = {0};
    int cur = 0, gallery = 0, frames = 0;
    f32 yaw = 0.6f, pitch = 0.35f, zoom = 2.5f, spin = 0;
    double last = plat_time(), fps_t = last;
    char title[160];
    /* test hooks: BRW_MODEL=<index or name part>, BRW_GALLERY=1, BRW_SHOT=<file.tga> */
    const char *env_model = plat_getenv("BRW_MODEL"), *env_shot = g->shot;
    if (plat_getenv("BRW_GALLERY")) gallery = 1;
    if (env_model) {
        cur = atoi(env_model);
        for (int i = 0; i < g_count; i++)
            if (strstr(g_models[i]->name, env_model)) { cur = i; break; }
        if (cur < 0 || cur >= g_count) cur = 0;
    }
    int frame_no = 0;
    const char *camenv = plat_getenv("BRW_CAM"); /* test: "yaw,pitch,zoom" fixed orbit, no spin */
    int fixed_cam = 0;
    if (camenv) {
        float cy_ = 0, cp_ = 0, cz_ = 0;
        if (sscanf(camenv, "%f,%f,%f", &cy_, &cp_, &cz_) == 3) {
            yaw = cy_; pitch = cp_; zoom = cz_; fixed_cam = 1;
        }
    }
    double work_sum = 0; /* CPU time per frame excluding vsync wait */
    while (!in.quit) {
        plat_poll(&in);
        if (in.pressed & BTN_BACK) break;
        double now = plat_time();
        f32 dt = (f32)(now - last);
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        if (g_count) {
            if (in.pressed & BTN_RIGHT) cur = (cur + 1) % g_count;
            if (in.pressed & BTN_LEFT) cur = (cur + g_count - 1) % g_count;
            if (in.pressed & BTN_DOWN) cur = (cur + g_count - 10) % g_count;
            if (in.pressed & BTN_UP) cur = (cur + 10) % g_count;
        }
        if (in.pressed & BTN_R) gallery = !gallery;
        yaw += in.lx * 2.0f * dt + in.rx * 2.0f * dt;
        pitch = CLAMP(pitch + in.ry * 1.5f * dt, -1.4f, 1.4f);
        zoom = CLAMP(zoom * (1.0f - in.ly * 1.5f * dt), 0.3f, 40.0f);
        if (!fixed_cam) spin += dt * 0.5f;

        plat_size(&w, &h);
        r_resize(w, h);
        f32 radius = 10.0f;
        Vec3 target = v3(0, 0, 0);
        if (!gallery && g_count) {
            const BrmHeader *mh = g_models[cur]->h;
            radius = mh->radius > 0.01f ? mh->radius : 1.0f;
            target = v3(0, (mh->bmin[1] + mh->bmax[1]) * 0.5f, 0);
        } else if (gallery) {
            radius = 60.0f;
        }
        f32 dist = radius * zoom;
        Vec3 eye = v3_add(target, v3(dist * cosf(pitch) * sinf(yaw), dist * sinf(pitch),
                                     dist * cosf(pitch) * cosf(yaw)));
        Mat4 proj = m4_perspective(1.0f, (f32)w / (f32)(h ? h : 1), dist * 0.02f, dist * 20.0f);
        Mat4 view = m4_look_at(eye, target, v3(0, 1, 0));
        r_frame_begin(&proj, &view, 0x6fa8dc, dist * 3.0f, dist * 15.0f);
        if (gallery) {
            int side = 1;
            while (side * side < g_count) side++;
            f32 cell = 120.0f / (f32)side;
            for (int i = 0; i < g_count; i++) {
                const BrmHeader *mh = g_models[i]->h;
                f32 s = mh->radius > 0.01f ? (cell * 0.45f) / mh->radius : 1.0f;
                Mat4 t = m4_translate(v3((i % side - side * 0.5f) * cell, 0, (i / side - side * 0.5f) * cell));
                Mat4 r = m4_rot_y(spin + i);
                Mat4 sc = m4_identity();
                sc.m[0] = sc.m[5] = sc.m[10] = s;
                Mat4 tr = m4_mul(&t, &r);
                Mat4 world = m4_mul(&tr, &sc);
                r_draw_model(g_models[i], &world);
            }
        } else if (g_count) {
            r_draw_ground(radius * 4.0f, g_models[cur]->h->bmin[1], 0x4a7a3a);
            Mat4 world = m4_rot_y(spin);
            /* skinned model: load its skeleton (next to the .brm) and play clip 0 */
            static int skel_for = -1;
            static Skeleton *skel;
            if (skel_for != cur && (g_models[cur]->h->flags & BRM_SKINNED)) {
                char sp[128];
                snprintf(sp, sizeof sp, "%.*s.brs", (int)strlen(g_models[cur]->name) - 4, g_models[cur]->name);
                skel = skel_load(g_mem, g->root, sp);
                skel_for = cur;
            }
            if (skel_for == cur && skel) {
                static BonePose pose[MAX_BONES];
                static Mat4 bones[MAX_BONES];
                const char *clip = plat_getenv("BRW_CLIP");
                skel_sample(skel, clip ? skel_find_clip(skel, clip) : 0, (f32)now, pose);
                skel_world(skel, pose, bones);
                r_draw_skinned(g_models[cur], &world, bones, skel->nbones);
            } else {
                r_draw_model(g_models[cur], &world);
            }
        }
        RenderStats st = r_frame_end();
        if (frame_no >= 10) work_sum += plat_time() - now;
        if (env_shot && ++frame_no == g->shot_frame) {
            r_screenshot(env_shot, w, h);
            LOG("%s: %u draws, %u tris, cpu %.2f ms/frame", env_shot, st.draw_calls, st.tris,
                work_sum / (g->shot_frame - 10) * 1000.0);
            in.quit = 1;
        }
        plat_swap();
        frames++;
        if (now - fps_t >= 0.5) {
            snprintf(title, sizeof title, "Redbeard Racers | %s [%d/%d] | %.0f fps | %u draws %u tris",
                     gallery ? "gallery" : (g_count ? g_models[cur]->name : "-"), cur + 1, g_count,
                     frames / (now - fps_t), (unsigned)st.draw_calls, (unsigned)st.tris);
            plat_set_title(title);
            frames = 0;
            fps_t = now;
        }
    }
    return 0;
}
