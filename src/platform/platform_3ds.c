/* 3DS platform (round 41, libctru): top screen 400x240 (3D off), circle pad / C-stick / buttons / touch screen, SD card,
 * the linear heap (the GPU and the DSP read from it - the whole game arena lives there).
 * Old 3DS and New 3DS in one program: on a New 3DS the faster CPU mode is switched on, the C-stick turns the camera and
 * ZR / ZL are gas and brake; on an old 3DS the camera turns by dragging on the touch screen.
 * BRW_N3DS (make N3DS=1) = the New 3DS's own version: stereoscopic 3D, all the memory, sees further, more people and cars.
 * Files: sdmc:/3ds/brw/brw.3dsx (sdmc:/3ds/brw_new3ds.3dsx), data in sdmc:/3ds/brw/data/, test hooks in sdmc:/3ds/brw/env.txt. */
#include <3ds.h>
#include <citro3d.h>
#include <stdio.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "../core/arena.h"
#include "../audio/audio.h"
#include "loadshow.h"

/* the heaps: most of the application memory as linear heap (models, textures, sounds, the GPU's buffers), a little
 * normal heap for malloc / stdio */
#ifdef BRW_N3DS
u32 __ctru_heap_size = 18u << 20; /* (a New 3DS gives ~124 MB: all but this becomes linear heap, whatever there is) */
u32 __ctru_linear_heap_size = 0;
#else
u32 __ctru_linear_heap_size = 46u << 20; /* (an old 3DS gives a program ~64 MB) */
#endif

void c3d_mem_log(void); /* render_c3d.c */
/* linear memory kept back from the game arena. Measured (plat_mem_log): textures, sound streams and the skin pool take ~5.2 MB, the
 * skin cache up to 1.9 MB more, the rest is spare */
#define RESERVE (10u << 20)
static u32 g_lin_low = 0xffffffffu;
void plat_mem_sample(void) { g_lin_low = MIN(g_lin_low, linearSpaceFree()); }

static int g_new3ds, g_ctrl = CTRL_3DS;
static u32 g_prev;
static int g_touch_prev, g_tx, g_ty;
static char g_note[80];
void c3d_present(void); /* render_c3d.c */

static int g_log_all, g_shown;
static u32 g_frames;
static PrintConsole *g_con; /* the bottom screen's console (16-12: the loading log) */

/* The loading screen (round 45): <data>/loading.img (tools/dev/loading_img.py) on the top screen with three blinking dots
 * (a thread: a long load never looks frozen); the bottom screen only the name and the latest log line. */
static int g_dot_x, g_dot_y, g_dot_s, g_dot_g;
static volatile int g_dots_run;
static Thread g_dots_th;

/* Both top frame buffers get the picture and the dots, the screen stays double-buffered all the time (a real 2DS hung at the
 * first frame when the loading switched it to single buffering and back), and the dots thread only writes memory + flushes
 * the CPU cache itself (no GSP calls from a second thread). */
static u8 *g_fbs[2];
static void top_rect(int x, int y, int w, int h, u8 v) { /* top screen: 240x400, columns from the bottom up, BGR */
    for (int b = 0; b < 2; b++) {
        if (!g_fbs[b]) continue;
        for (int i = x; i < x + w && i < 400; i++)
            for (int j = y; j < y + h && j < 240; j++) memset(g_fbs[b] + (i * 240 + 239 - j) * 3, v, 3);
        svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)g_fbs[b], 240 * 400 * 3);
    }
}
static void dots_thread(void *arg) {
    (void)arg;
    for (int ph = 0; g_dots_run; ph = (ph + 1) % 3) {
        for (int k = 0; k < 3; k++) top_rect(g_dot_x + k * g_dot_g, g_dot_y, g_dot_s, g_dot_s, k <= ph ? 235 : 0);
        for (int t = 0; t < 8 && g_dots_run; t++) svcSleepThread(50000000LL);
    }
}
static void dots_stop(void) {
    if (!g_dots_th) return;
    g_dots_run = 0;
    if (threadJoin(g_dots_th, 1000000000ULL) == 0) threadFree(g_dots_th); /* (at most 1 s: never hang here) */
    g_dots_th = NULL;
}
char g_plat_lang[4];
static void loading_picture(void) {
    char lp[64];
    snprintf(lp, sizeof lp, "sdmc:/3ds/brw/data/loading_%s.img", g_plat_lang);
    FILE *f = fopen(lp, "rb");
    if (!f) f = fopen("sdmc:/3ds/brw/data/loading.img", "rb");
    if (!f) return;
    u16 hd[8];
    int w = 0, h = 0;
    if (fread(hd, 2, 8, f) == 8 && !memcmp(hd, "BRL1", 4)) w = hd[2], h = hd[3];
    u8 *img = w > 0 && w <= 400 && h > 0 && h <= 240 ? malloc((size_t)w * h * 3) : NULL;
    if (!img || fread(img, 3, (size_t)w * h, f) != (size_t)w * h) {
        free(img);
        fclose(f);
        return;
    }
    fclose(f);
    int x0 = (400 - w) / 2, y0 = (240 - h) / 2;
    for (int b = 0; b < 2; b++) { /* the back buffer, shown with a swap, then the other one */
        u8 *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
        memset(fb, 0, 240 * 400 * 3);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                u8 *d = fb + ((x0 + x) * 240 + 239 - (y0 + y)) * 3;
                const u8 *s3 = img + ((size_t)y * w + x) * 3;
                d[0] = s3[2], d[1] = s3[1], d[2] = s3[0];
            }
        g_fbs[b] = fb;
        gfxFlushBuffers();
        gfxScreenSwapBuffers(GFX_TOP, false);
        gspWaitForVBlank();
    }
    free(img);
    g_dot_x = x0 + hd[4], g_dot_y = y0 + hd[5], g_dot_s = hd[6], g_dot_g = hd[7];
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    g_dots_run = 1;
    g_dots_th = threadCreate(dots_thread, NULL, 8 * 1024, prio - 1, -2, false); /* (above the loading: it gets its turn) */
}

/* The loading slideshow (loadshow.h): the first picture is read before anything else and put in both top frame buffers
 * ("nothing on the screen" as short as possible); then a thread on the SECOND CPU core (the system core: it
 * costs the loading nothing) zooms and fades it in the frame buffer on the screen (only memory + cache flushes from that
 * thread, as the dots), while the next picture streams in, SHOW_CHUNK bytes a frame, into the other buffer.
 * The pictures are stored as the frame buffer is laid out (columns, bottom up, BGR - tools/dev/loadscreens.py fmt 2). */
#define SHOW_CHUNK (32 * 1024)
static int g_load_started; /* 21-12: plat_loading_start has run (the language menu's frames come before it) */
static double g_t0;
static int g_show_n;
static double g_show_per, g_show_first, g_show_last, g_show_ms;
static volatile int g_show_run;
static Thread g_show_th;
static u8 *g_show_buf[2];
static int g_show_w, g_show_h, g_show_has[2] = {-1, -1}, g_show_slot, g_show_fk, g_show_core;
static FILE *g_show_f;
static size_t g_show_got;
static u32 g_show_frames;
static FILE *show_open(int k) {
    char path[96];
    snprintf(path, sizeof path, "sdmc:/3ds/brw/data/load/3ds_%d.brl", k);
    FILE *f = arena_fopen(path, NULL, NULL);
    if (!f) return NULL;
    u8 hd[16];
    int ok = fread(hd, 1, 16, f) == 16 && !memcmp(hd, "BRL2", 4) && hd[8] == 2;
    int w = ok ? hd[4] | hd[5] << 8 : 0, h = ok ? hd[6] | hd[7] << 8 : 0;
    if (!ok || w < 400 || h < 240 || w > 1024 || h > 512 || (g_show_w && (w != g_show_w || h != g_show_h))) {
        fclose(f);
        return NULL;
    }
    g_show_w = w, g_show_h = h;
    return f;
}
static void show_stream(int whole) {
    if (!g_show_f) return;
    size_t size = (size_t)g_show_w * g_show_h * 3, n = size - g_show_got;
    if (!whole && n > SHOW_CHUNK) n = SHOW_CHUNK;
    size_t r = fread(g_show_buf[g_show_slot ^ 1] + g_show_got, 1, n, g_show_f);
    g_show_got += r;
    if (r != n || g_show_got >= size) {
        fclose(g_show_f);
        g_show_f = NULL;
        g_show_has[g_show_slot ^ 1] = g_show_got >= size ? g_show_fk : -1;
    }
}
#ifdef BRW_N3DS
static void dep_load(int slot, int k);
#endif
static void show_next(int k) {
    if (g_show_f || g_show_n < 2 || g_show_has[g_show_slot ^ 1] == k) return;
    g_show_has[g_show_slot ^ 1] = -1;
    if ((g_show_f = show_open(k))) {
        g_show_fk = k, g_show_got = 0;
#ifdef BRW_N3DS
        dep_load(g_show_slot ^ 1, k);
#endif
    }
}
#ifdef BRW_N3DS
/* The New 3DS: the pictures in stereoscopic 3D while the slider is up. Each has a depth map (load/3ds_<n>.dep, tools: a quarter of its
 * size, the same layout, 255 = nearest); every screen pixel is fetched a little to the side for each eye, the further off the more:
 * the nearest things sit in the screen, the rest behind it - like looking in through a window. */
#define DEP_MAX (128 * 80)
#define DEP_SHIFT 7.0f /* the furthest things: this many pixels to the side for each eye, slider at the top */
static u8 g_dep[2][DEP_MAX];
static int g_dep_w[2], g_dep_h[2]; /* (0: that picture has none) */
static u8 *g_fbr[2];               /* the right eye's frame buffers */
f32 stereo_slider(void) {
    const char *e = plat_getenv("BRW_STEREO"); /* (test: 0..1) */
    f32 s = e ? (f32)atof(e) : osGet3DSliderState();
    return s > 0.02f ? MIN(s, 1.0f) : 0.0f;
}
static void dep_load(int slot, int k) {
    char path[96];
    u8 hd[8];
    g_dep_w[slot] = 0;
    snprintf(path, sizeof path, "sdmc:/3ds/brw/data/load/3ds_%d.dep", k);
    FILE *f = arena_fopen(path, NULL, NULL);
    if (!f) return;
    if (fread(hd, 1, 8, f) == 8 && !memcmp(hd, "BRD1", 4)) {
        int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8;
        if (w > 1 && h > 1 && w * h <= DEP_MAX && fread(g_dep[slot], 1, (size_t)w * h, f) == (size_t)w * h) g_dep_h[slot] = h, g_dep_w[slot] = w;
    }
    fclose(f);
}
static void show_draw3(u8 *fbl, u8 *fbr, float zoom, float bright, float slider) {
    static u16 iy[240], dy[240];
    static u8 fy[240], dfy[240];
    int w = g_show_w, h = g_show_h, b = (int)(bright * 256), dw = g_dep_w[g_show_slot], dh = g_dep_h[g_show_slot];
    long x0, y0, st, far = (long)(slider * DEP_SHIFT * 65536.0f) / 255;
    ls_window(w, h, 400, 240, zoom * 1.04f, &x0, &y0, &st); /* (a little nearer: room at the sides for the shift) */
    for (int q = 0; q < 240; q++) {
        long s = ((long)(h - 1) << 16) - (y0 + (239 - q) * st);
        s = CLAMP(s, 0, ((long)(h - 1) << 16) - 1);
        iy[q] = (u16)((s >> 16) * 3), fy[q] = (u8)(s >> 8);
        s = MIN((long)((s64)s * dh / h), ((long)(dh - 1) << 16) - 1);
        dy[q] = (u16)(s >> 16), dfy[q] = (u8)(s >> 8);
    }
    const u8 *px = g_show_buf[g_show_slot], *dep = g_dep[g_show_slot];
    const long smax = ((long)(w - 1) << 16) - 1;
    for (int x = 0; x < 400; x++) {
        long sx = x0 + x * st, ds = CLAMP((long)((s64)sx * dw / w), 0, ((long)(dw - 1) << 16) - 1);
        const u8 *d0 = dep + (ds >> 16) * dh, *d1 = d0 + dh;
        int df = (int)(ds >> 8) & 255;
        u8 *out[2] = {fbl + x * 240 * 3, fbr + x * 240 * 3};
        for (int q = 0; q < 240; q++) {
            int k = dy[q], g = fy[q];
            int a = d0[k] * 256 + (d1[k] - d0[k]) * df, c = d0[k + 1] * 256 + (d1[k + 1] - d0[k + 1]) * df;
            long shift = (255 - ((a * 256 + (c - a) * dfy[q]) >> 16)) * far;
            for (int eye = 0; eye < 2; eye++) { /* (far = further left for the left eye, further right for the right one) */
                long s = eye ? sx - shift : sx + shift;
                s = CLAMP(s, 0, smax);
                int f = (int)(s >> 8) & 255;
                const u8 *p = px + (s >> 16) * h * 3 + iy[q], *p1 = p + h * 3;
                u8 *d = out[eye] + q * 3;
                for (int i = 0; i < 3; i++) {
                    int u = p[i] * 256 + (p1[i] - p[i]) * f, v = p[i + 3] * 256 + (p1[i + 3] - p[i + 3]) * f;
                    int r = (u * 256 + (v - u) * g) >> 16;
                    d[i] = (u8)(b >= 256 ? r : r * b >> 8);
                }
            }
        }
    }
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)fbl, 240 * 400 * 3);
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)fbr, 240 * 400 * 3);
}
#endif
static void show_draw(u8 *fb, float zoom, float bright);
static void show_draw_b(int buf, float zoom, float bright) { /* the picture into frame buffer `buf` (New 3DS, slider up: both eyes') */
#ifdef BRW_N3DS
    f32 s = stereo_slider();
    if (s > 0.0f && g_dep_w[g_show_slot] && g_fbr[buf]) { show_draw3(g_fbs[buf], g_fbr[buf], zoom, bright, s); return; }
#endif
    show_draw(g_fbs[buf], zoom, bright);
}
/* one screen column at a time: the two source columns blended once, then sampled up the column */
static void show_draw(u8 *fb, float zoom, float bright) {
    static u16 iy[240];
    static u8 fy[240], col[512 * 3];
    int w = g_show_w, h = g_show_h, b = (int)(bright * 256);
    long x0, y0, st;
    ls_window(w, h, 400, 240, zoom, &x0, &y0, &st);
    int lo = h, hi = 0;
    for (int q = 0; q < 240; q++) { /* (q: the frame buffer's row, from the bottom; the picture's too) */
        long s = ((long)(h - 1) << 16) - (y0 + (239 - q) * st);
        int k = (int)(s >> 16);
        k = k < 0 ? 0 : k > h - 2 ? h - 2 : k;
        iy[q] = (u16)k, fy[q] = (u8)(s >> 8);
        lo = k < lo ? k : lo, hi = k + 1 > hi ? k + 1 : hi;
    }
    const u8 *px = g_show_buf[g_show_slot];
    for (int x = 0; x < 400; x++) {
        long sx = x0 + x * st;
        int k = (int)(sx >> 16), f = (int)(sx >> 8) & 255;
        if (k > w - 2) k = w - 2;
        const u8 *c0 = px + (size_t)k * h * 3, *c1 = c0 + h * 3;
        for (int i = lo * 3; i < hi * 3 + 3; i++) col[i] = (u8)(c0[i] + (((c1[i] - c0[i]) * f) >> 8));
        u8 *d = fb + x * 240 * 3;
        for (int q = 0; q < 240; q++, d += 3) {
            const u8 *p = col + iy[q] * 3;
            int g = fy[q];
            for (int c = 0; c < 3; c++) {
                int v = p[c] + (((p[c + 3] - p[c]) * g) >> 8);
                d[c] = (u8)(b >= 256 ? v : v * b >> 8);
            }
        }
    }
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)fb, 240 * 400 * 3);
}
static void show_main(void *arg) {
    (void)arg;
    double t0 = plat_time();
    while (g_show_run) {
        double a = plat_time();
        int k;
        float zoom, bright;
        ls_at(a - t0, g_show_per, g_show_n, &k, &zoom, &bright);
        bright *= ls_out(a);
        if (k != g_show_has[g_show_slot]) {
            if (g_show_f && g_show_fk == k) show_stream(1);
            if (g_show_has[g_show_slot ^ 1] == k) g_show_slot ^= 1;
        }
        if (g_show_has[g_show_slot] >= 0 && g_fbs[1]) {
            show_draw_b(1, zoom, bright);
            g_show_frames++;
        }
        int cur = g_show_has[g_show_slot] >= 0 ? g_show_has[g_show_slot] : k;
        show_next(cur + 1 < g_show_n ? cur + 1 : 0);
        show_stream(0);
        double used = plat_time() - a;
        g_show_ms += used * 1000.0;
        if (used < 1.0 / 15) svcSleepThread((s64)((1.0 / 15 - used) * 1e9)); /* (15 frames a second) */
    }
}
static void show_stop(void) {
    if (!g_show_th) return;
    g_show_run = 0;
    if (threadJoin(g_show_th, 2000000000ULL) == 0) threadFree(g_show_th);
    g_show_th = NULL;
    LOG("slideshow: %d pictures, %.2f s each (last load %.2f s), the first one up %.2f s after the start; %u frames, %.1f ms a frame (core %d)",
        g_show_n, g_show_per, g_show_last, g_show_first, (unsigned)g_show_frames, g_show_frames ? g_show_ms / g_show_frames : 0.0, g_show_core);
    if (g_show_f) fclose(g_show_f);
    g_show_f = NULL;
    for (int b = 0; b < 2; b++) free(g_show_buf[b]), g_show_buf[b] = NULL;
}
static int show_start(void) {
    char path[96];
    for (g_show_n = 0; g_show_n < LS_MAX; g_show_n++) {
        snprintf(path, sizeof path, "sdmc:/3ds/brw/data/load/3ds_%d.brl", g_show_n);
        if (!arena_file_there(path)) break;
    }
    if (!g_show_n || !(g_show_f = show_open(0))) return 0;
    for (int b = 0; b < 2; b++)
        if (!(g_show_buf[b] = malloc((size_t)g_show_w * g_show_h * 3))) {
            fclose(g_show_f);
            g_show_f = NULL;
            return 0;
        }
    g_show_fk = 0, g_show_got = 0, g_show_slot = 1;
    show_stream(1);
    g_show_slot = 0;
    if (g_show_has[0] != 0) return 0;
#ifdef BRW_N3DS
    dep_load(0, 0);
    gfxSet3D(true); /* (all through the loading: with the slider down the console itself shows only the left eye; the game's
                     * first frame sets it as the slider is - render_c3d.c) */
#endif
    for (int b = 0; b < 2; b++) { /* the back buffer, shown with a swap, then the other one (as the old picture) */
        g_fbs[b] = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
#ifdef BRW_N3DS
        g_fbr[b] = gfxGetFramebuffer(GFX_TOP, GFX_RIGHT, NULL, NULL);
        if (b) memcpy(g_fbs[1], g_fbs[0], 240 * 400 * 3), memcpy(g_fbr[1], g_fbr[0], 240 * 400 * 3); /* (drawn once: up sooner) */
        else
#endif
        show_draw_b(b, 1.0f, 1.0f);
        gfxFlushBuffers();
        gfxScreenSwapBuffers(GFX_TOP, gfxIs3D());
        gspWaitForVBlank();
    }
#ifdef BRW_N3DS
    if (plat_getenv("BRW_LOADSHOT")) { /* (test: the first picture as it is on the screen: both eyes' frame buffers, one after the other) */
        FILE *f = fopen("sdmc:/3ds/brw/loadshot.raw", "wb");
        if (f) fwrite(g_fbs[1], 1, 240 * 400 * 3, f), fwrite(g_fbr[1], 1, 240 * 400 * 3, f), fclose(f);
    }
#endif
    g_show_first = plat_time() - g_t0;
    g_show_last = ls_last_time("sdmc:/3ds/brw/loadtime.txt", 10.0);
    g_show_per = g_show_last / g_show_n < LS_MIN_PER ? LS_MIN_PER : g_show_last / g_show_n;
    g_show_run = 1;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    APT_SetAppCpuTimeLimit(50); /* (the system core: half of it for the slideshow) */
#ifdef BRW_N3DS
    g_show_core = 2; /* (the New 3DS's third core: nobody else uses it) */
    g_show_th = threadCreate(show_main, NULL, 16 * 1024, prio - 1, 2, false);
    if (!g_show_th)
#endif
    {
        g_show_core = 1;
        g_show_th = threadCreate(show_main, NULL, 16 * 1024, prio - 1, 1, false);
    }
    if (!g_show_th) { /* (no second core to be had: on the loading's core, above it) */
        g_show_core = 0;
        g_show_th = threadCreate(show_main, NULL, 16 * 1024, prio - 1, -2, false);
    }
    if (!g_show_th) g_show_run = 0;
    return 1;
}

/* 16-12: while loading, the bottom screen is the log - every line scrolls up from the bottom (red: something
 * went wrong), so a player whose game hangs or stops can see (and photograph) where. The loading only puts the line in a
 * ring; a small thread above it prints the new ones every 50 ms (the console's scrolling never slows the loading). */
#define BL_RING 64
#define BL_W 80 /* (two rows of the 40-column console at most) */
static char g_bl[BL_RING][BL_W];
static volatile u32 g_bl_n, g_bl_shown;
static volatile int g_bl_run;
static Thread g_bl_th;
static void bl_print(void) {
    u32 n = g_bl_n, i = g_bl_shown;
    if (i == n) return;
    if (n - i > 26) i = n - 26; /* (far behind: only what fits) */
    for (; i < n; i++) {
        const char *l = g_bl[i % BL_RING];
        int bad = strstr(l, "full") || strstr(l, "rror") || strstr(l, "cannot") || strstr(l, "fail") || strstr(l, "missing") || strstr(l, "crash");
        int good = strstr(l, "LOAD TIME") || strstr(l, "memory peak");
        printf("%s\n%s", bad ? "\x1b[31;1m" : good ? "\x1b[32;1m" : "\x1b[37m", l);
    }
    printf("\x1b[0m");
    g_bl_shown = n;
    u16 w = 0, h = 0;
    u8 *fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &w, &h);
    if (fb) svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)fb, (u32)w * h * gspGetBytesPerPixel(gfxGetScreenFormat(GFX_BOTTOM)));
}
static void bl_thread(void *arg) {
    (void)arg;
    while (g_bl_run) {
        bl_print();
        svcSleepThread(50000000LL);
    }
}
static void bl_stop(void) {
    if (!g_bl_th) return;
    g_bl_run = 0;
    if (threadJoin(g_bl_th, 1000000000ULL) == 0) threadFree(g_bl_th);
    g_bl_th = NULL;
    bl_print(); /* (the last lines) */
}

void plat_log_line(const char *line) {
    if (g_shown) return;
    char *d = g_bl[g_bl_n % BL_RING];
    int k = 0;
    for (const unsigned char *p = (const unsigned char *)line; *p && k < BL_W - 1; p++) /* (the console has no UTF-8: ? for Æ Ø Å) */
        if (*p >= 0x20 && *p < 0x80) d[k++] = (char)*p;
        else if (*p >= 0xC0) d[k++] = '?';
    d[k] = 0;
    __sync_synchronize();
    g_bl_n++;
}

/* the game stopped before its first frame: keep the text on the bottom screen until a button */
static void hold_screen(void) {
    if (g_shown) return;
    dots_stop();
    show_stop();
    bl_stop();
    printf("\n\x1b[31;1mGAME STOPPED - log: 3ds/brw/log.txt\nPress START\x1b[0m");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
}

int plat_init(const char *title, int w, int h) {
    (void)title; (void)w; (void)h;
    g_t0 = plat_time();
    osSetSpeedupEnable(true); /* New 3DS: 804 MHz + L2 cache (an old 3DS ignores it) */
    bool n3 = false;
    APT_CheckNew3DS(&n3);
    g_new3ds = n3;
    g_ctrl = n3 ? CTRL_N3DS : CTRL_3DS;
    gfxInitDefault();
    gfxSet3D(false);
    PrintConsole *con = g_con = consoleInit(GFX_BOTTOM, NULL); /* the log on the bottom screen */
#ifdef BRW_N3DS
    if (!n3) { /* this version is too much for an old 3DS / 2DS */
        printf("\n\n This version is for the New Nintendo 3DS.\n\n Use \x1b[33;1mRedbeard Racers\x1b[0m (brw.3dsx) here.\n\n Press START");
        while (aptMainLoop()) {
            hidScanInput();
            if (hidKeysDown() & KEY_START) break;
            gspWaitForVBlank();
        }
        gfxExit();
        exit(0);
    }
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 16); /* (4 MB: it sees further) */
#else
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 8); /* (2 MB: ~1000+ draws a frame on the island - the default ran over) */
#endif
    printf("\x1b[33;1m REDBEARD RACERS\x1b[0m\n\x1b[36m INDLAESER ...\x1b[0m\n\x1b[34m----------------------------------------\x1b[0m");
    if (con) consoleSetWindow(con, 0, 3, 40, 27); /* (the log scrolls under the title) */
    {
        s32 prio = 0x30;
        svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
        g_bl_run = 1;
        g_bl_th = threadCreate(bl_thread, NULL, 8 * 1024, prio - 1, -2, false);
    }
    atexit(hold_screen);
    { /* the log file: always while loading (a hang / crash leaves a trace), all the time with BRW_LOG=1 / tests */
        extern FILE *g_log_file;
        g_log_all = (plat_getenv("BRW_SHOT") || plat_getenv("BRW_LOG")) && !plat_getenv("BRW_LOGROLL"); /* (BRW_LOGROLL: test the small log) */
        if (g_log_all) g_log_file = fopen("sdmc:/3ds/brw/log.txt", "w"); /* (the full log: BRW_LOG=1 / tests) */
        else log_rolling("sdmc:/3ds/brw/log.txt", "sdmc:/3ds/brw/log_old.txt"); /* (16-12: always a small one, 2 x 50 KB at most) */
    }
    LOG("3DS: %s, linear heap free %u KB", g_new3ds ? "New 3DS" : "3DS", (unsigned)(linearSpaceFree() >> 10));
    return 1;
}

/* 21-12: the loading screen starts here - after the language menu (lang_choose); the load time is measured from here */
void plat_loading_start(void) {
    g_t0 = plat_time();
    g_load_started = 1;
    if (!show_start()) loading_picture();
}

static f32 axis(int v, f32 range) {
    f32 f = (f32)v / range;
    const f32 dz = 0.2f; /* (a worn circle pad drifts: a bigger dead zone, rescaled so a full push is still 1) */
    if (f > -dz && f < dz) return 0.0f;
    f = (f > 0 ? f - dz : f + dz) / (1.0f - dz);
    return CLAMP(f, -1.0f, 1.0f);
}

void plat_poll(Input *in) {
    hidScanInput();
    u32 k = hidKeysHeld(), b = 0;
    /* A jump, B run / handbrake, X get in/out / buy, Y taunt (and quit in the pause), R fire, L grab (car: next tune),
     * Start pause, Select the controls, d-pad left/right = weapon, up/down = power-up (and menus) */
    if (k & KEY_A) b |= BTN_A;
    if (k & KEY_B) b |= BTN_B;
    if (k & KEY_X) b |= BTN_X;
    if (k & KEY_Y) b |= BTN_Y | BTN_TAUNT;
    if (k & KEY_R) b |= BTN_FIRE;
    if (k & KEY_L) b |= BTN_R;
    if (k & KEY_START) b |= BTN_BACK;
    if (k & KEY_SELECT) b |= BTN_HELP;
    if (k & KEY_DRIGHT) b |= BTN_L | BTN_RIGHT;
    if (k & KEY_DLEFT) b |= BTN_WPN_PREV | BTN_LEFT;
    if (k & KEY_DUP) b |= BTN_PU | BTN_UP;
    if (k & KEY_DDOWN) b |= BTN_PU_PREV | BTN_DOWN;
    circlePosition cp;
    hidCircleRead(&cp);
    in->lx = axis(cp.dx, 150.0f);
    in->ly = axis(cp.dy, 150.0f);
    in->rx = in->ry = 0;
    if (g_new3ds) { /* C-stick: the camera; ZR / ZL: gas / brake in the car */
        circlePosition cs;
        hidCstickRead(&cs);
        in->rx = axis(cs.dx, 140.0f);
        in->ry = axis(cs.dy, 140.0f);
    }
    /* in the car: R = gas, L = brake / reverse (New 3DS: ZR / ZL too), the circle pad only steers. On foot the game does
     * not read gas/rev, so R still shoots and L still grabs there. */
    in->triggers = 1;
    in->gas = (k & (KEY_R | KEY_ZR)) ? 1.0f : 0.0f;
    in->rev = (k & (KEY_L | KEY_ZL)) ? 1.0f : 0.0f;
    if (k & KEY_TOUCH) { /* dragging on the touch screen turns the camera (both models) */
        touchPosition tp;
        hidTouchRead(&tp);
        if (g_touch_prev) {
            in->rx = CLAMP((f32)(tp.px - g_tx) * 0.18f, -1.0f, 1.0f);
            in->ry = CLAMP((f32)(g_ty - tp.py) * 0.18f, -1.0f, 1.0f);
        }
        g_tx = tp.px, g_ty = tp.py;
        g_touch_prev = 1;
    } else {
        g_touch_prev = 0;
    }
    in->pressed = b & ~g_prev;
    in->held = b;
    in->any = (hidKeysDown() & ~(KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT | KEY_CSTICK_UP | KEY_CSTICK_DOWN | KEY_CSTICK_LEFT | KEY_CSTICK_RIGHT)) != 0; /* (every button + a touch; not a stick nudge) */
    in->quit = !aptMainLoop();
    g_prev = b;
}

int plat_cheat(void) { return 0; } /* (no keyboard) */
void plat_text_mode(int on) { (void)on; }
u32 plat_text_char(void) { return 0; }
int plat_ctrl(void) { return g_ctrl; }
void plat_rumble(f32 strength, f32 seconds) { (void)strength; (void)seconds; } /* (no motor) */

void plat_swap(void) {
    if (!g_shown && g_load_started) { /* the first frame: the loading picture goes */
        LOG("first frame: stopping the loading dots");
        snd_stream_stop(1.0f); /* (the loading song fades out) */
        if (g_show_run && !plat_getenv("BRW_SHOT")) { /* 18-12: the picture fades to black first (the show thread draws it) */
            g_ls_out_t0 = plat_time();
            svcSleepThread((s64)((LS_OUT + 0.1) * 1e9));
        }
        dots_stop();
        show_stop();
        bl_stop();
        double secs = plat_time() - g_t0;
        char extra[96];
        extern double g_io_time;
        extern u32 g_io_files, g_io_kb;
        snprintf(extra, sizeof extra, "%s: %u files, %u KB, SD %.2f s", g_new3ds ? "New 3DS" : "3DS", (unsigned)g_io_files,
                 (unsigned)g_io_kb, g_io_time);
        LOG("LOAD TIME %.2f s (start -> first frame; %s)", secs, extra);
        ls_save_time("sdmc:/3ds/brw/loadtime.txt", secs, extra);
        if (g_con) consoleSetWindow(g_con, 0, 0, 40, 30);
        printf("\x1b[2J");
    }
    if (g_load_started) g_shown = 1; /* (21-12 fix: the language menu's frames come before the loading screen - they must not count as the
                                      * first frame, or the slideshow thread was never stopped: it and the game fought over the screen) */
    if (++g_frames == 600 && !g_log_all) {
        extern FILE *g_log_file;
        LOG("start ok (600 frames)");
    }
    if (g_frames <= 3) LOG("frame %u: present", (unsigned)g_frames); /* (a real 2DS hung at the first frame: where) */
    c3d_present();
    if (g_frames <= 3 || g_frames == 60) LOG("frame %u: shown", (unsigned)g_frames);
}

double plat_time(void) { return (double)svcGetSystemTick() / (double)SYSCLOCK_ARM11; }

void plat_size(int *w, int *h) {
    *w = 400;
    *h = 240;
}
void plat_set_title(const char *t) { (void)t; }
const char *plat_data_root(void) { return "sdmc:/3ds/brw/data"; }
const char *plat_mem_note(void) { return g_note; }

/* how full the memory outside the game's arena is (tests: at the end; a frame: the most commands) */
void plat_mem_log(const char *when) {
    plat_mem_sample();
    struct mallinfo mi = mallinfo();
    LOG("memory %s: linear heap %u KB free (lowest %u) of %u, normal heap %u KB, %u KB taken from the system, %u KB in use", when, (unsigned)(linearSpaceFree() >> 10), (unsigned)(g_lin_low >> 10),
        (unsigned)(envGetLinearHeapSize() >> 10), (unsigned)(envGetHeapSize() >> 10), (unsigned)(mi.arena >> 10), (unsigned)(mi.uordblks >> 10));
    c3d_mem_log();
}

size_t plat_big_avail(void) {
    u32 f = linearSpaceFree();
    return f > RESERVE ? f - RESERVE : 0;
}
void *plat_big_alloc(size_t size) {
    void *p = linearAlloc(size);
    LOG("linear: want %u KB -> %s (free %u KB)", (unsigned)(size >> 10), p ? "ok" : "NO ROOM", (unsigned)(linearSpaceFree() >> 10));
    if (!p) snprintf(g_note, sizeof g_note, "MANGLER %u KB", (unsigned)(size >> 10));
    return p;
}
void *plat_small_alloc(size_t size) { return plat_big_alloc(size); } /* (the music: the DSP reads it - linear too) */

/* Test hooks without a command line: KEY=VALUE lines in sdmc:/3ds/brw/env.txt */
const char *plat_getenv(const char *name) {
    static char buf[1024];
    static size_t n;
    static int loaded;
    if (!loaded) {
        loaded = 1;
        FILE *f = fopen("sdmc:/3ds/brw/env.txt", "rb");
        if (f) {
            n = fread(buf, 1, sizeof buf - 1, f);
            fclose(f);
        }
        for (size_t i = 0; i < n; i++)
            if (buf[i] == '\r' || buf[i] == '\n') buf[i] = 0;
    }
    size_t len = strlen(name);
    for (size_t i = 0; i < n; i += strlen(buf + i) + 1)
        if (!strncmp(buf + i, name, len) && buf[i + len] == '=') return buf + i + len + 1;
    return NULL;
}

void plat_shutdown(void) {
    extern FILE *g_log_file;
    if (g_log_file) fclose(g_log_file);
    g_log_file = NULL;
    g_shown = 1; /* (a normal quit) */
    dots_stop();
    plat_bg_wait(); /* (21-12: no thread may still run when exit() frees the heap its stack is in - the audio: atexit) */
    C3D_Fini();
    gfxExit();
    exit(0);
}

/* background jobs (plat_bg_run): a thread on the application core below the main thread's priority - it runs while
 * the game waits for the GPU / the vertical blank, and while it waits for the SD card the game runs */
static Thread g_bg;
static void (*g_bg_fn)(void *);
static void *g_bg_arg;
static volatile int g_bg_busy;
static void bg_main(void *a) {
    (void)a;
    g_bg_fn(g_bg_arg);
    g_bg_busy = 0;
}
int plat_bg_busy(void) { return g_bg_busy; }
void plat_bg_wait(void) {
    if (!g_bg) return;
    threadJoin(g_bg, U64_MAX);
    threadFree(g_bg);
    g_bg = NULL;
}
int plat_bg_run(void (*fn)(void *), void *arg) {
    if (g_bg_busy) return 0;
    plat_bg_wait();
    g_bg_fn = fn, g_bg_arg = arg;
    g_bg_busy = 1;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    g_bg = threadCreate(bg_main, NULL, 32 * 1024, prio + 1, -2, false);
    if (!g_bg) {
        fn(arg);
        g_bg_busy = 0;
    }
    return 1;
}
