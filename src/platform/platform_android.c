/* Android TV platform (a NativeActivity: no Java): EGL + OpenGL ES 2.0 window, the pad / remote / keyboard through the
 * activity's input queue, the data in the app's files folder (Android/data/<package>/files: pack.bin, load/, music/,
 * radio/, loading*.img - pushed with adb, tools/make_android.py), env.txt there = test settings (KEY=VALUE, as on the Wii).
 * The game's main() runs on the activity's native thread (android_native_app_glue). */
#include <android/log.h>
#include <sys/system_properties.h>
#include <android/native_window.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/resource.h>

#include "platform.h"
#include "../core/arena.h"
#include "../audio/audio.h"
#include "loadshow.h"
#include "../render/render.h"
#include <SDL2/SDL.h> /* (android_audio_*: sdl_android.c) */

int main(int argc, char **argv); /* (game/main.c) */

char g_android_files[512];
static char g_android_data[600]; /* (the game data: android_import.c's data_folder; empty = g_android_files) */
char g_plat_lang[4];
static struct android_app *g_app;
static EGLDisplay g_dpy = EGL_NO_DISPLAY;
static EGLContext g_ctx = EGL_NO_CONTEXT;
static EGLConfig g_cfg;
static EGLSurface g_surf = EGL_NO_SURFACE, g_pbuf = EGL_NO_SURFACE;
static EGLint g_visual;
static int g_w = 1280, g_h = 720;   /* the size we draw at (the TV's scaler makes it full screen) */
static int g_resumed, g_focused, g_quit;
static int g_test;
static double g_t0;

/* ---------------------------------------------------------------- input state (filled by on_input) */
enum { PB_A, PB_B, PB_X, PB_Y, PB_L1, PB_R1, PB_THUMBL, PB_START, PB_SELECT, PB_DL, PB_DR, PB_DU, PB_DD, PB_N };
static u8 g_pb[PB_N];         /* pad buttons held */
static f32 g_ax[8];           /* pad axes: lx ly rx ry lt rt hatx haty */
static u8 g_key[320];         /* remote / keyboard keys held (AKEYCODE_*) */
static int g_any, g_pad_seen;
static int g_ctrl = CTRL_PAD;

static int is_pad(int32_t src) { return (src & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK; }
static int pad_button(int32_t kc) {
    switch (kc) {
    case AKEYCODE_BUTTON_A: return PB_A;
    case AKEYCODE_BUTTON_B: return PB_B;
    case AKEYCODE_BUTTON_X: return PB_X;
    case AKEYCODE_BUTTON_Y: return PB_Y;
    case AKEYCODE_BUTTON_L1: return PB_L1;
    case AKEYCODE_BUTTON_R1: return PB_R1;
    case AKEYCODE_BUTTON_THUMBL: return PB_THUMBL;
    case AKEYCODE_BUTTON_START: return PB_START;
    case AKEYCODE_BUTTON_SELECT: case AKEYCODE_BACK: return PB_SELECT; /* (Android's Xbox 360 layout: the Back button is BACK) */
    case AKEYCODE_DPAD_LEFT: return PB_DL;
    case AKEYCODE_DPAD_RIGHT: return PB_DR;
    case AKEYCODE_DPAD_UP: return PB_DU;
    case AKEYCODE_DPAD_DOWN: return PB_DD;
    }
    return -1;
}
/* the remote's and a keyboard's keys the game uses (everything else - volume, home - goes to Android) */
static int game_key(int32_t kc) {
    switch (kc) {
    case AKEYCODE_DPAD_LEFT: case AKEYCODE_DPAD_RIGHT: case AKEYCODE_DPAD_UP: case AKEYCODE_DPAD_DOWN:
    case AKEYCODE_DPAD_CENTER: case AKEYCODE_ENTER: case AKEYCODE_BACK: case AKEYCODE_ESCAPE: case AKEYCODE_MENU:
    case AKEYCODE_SPACE: case AKEYCODE_SHIFT_LEFT: case AKEYCODE_CTRL_LEFT: case AKEYCODE_TAB: case AKEYCODE_GRAVE:
    case AKEYCODE_F1: case AKEYCODE_MEDIA_PLAY_PAUSE:
        return 1;
    }
    return kc >= AKEYCODE_A && kc <= AKEYCODE_Z;
}

/* the pad's own button codes (Linux BTN_*, the same for every Xbox / Xbox-like pad): read first, so a box whose key layout
 * turns the pad's buttons into remote keys (one opened an app on the A button) still gives the game its buttons */
static int pad_scan(int32_t sc) {
    switch (sc) {
    case 304: return PB_A;      /* BTN_A */
    case 305: return PB_B;      /* BTN_B */
    case 307: return PB_X;      /* BTN_X */
    case 308: return PB_Y;      /* BTN_Y */
    case 310: return PB_L1;     /* BTN_TL */
    case 311: return PB_R1;     /* BTN_TR */
    case 314: return PB_SELECT; /* BTN_SELECT (Back) */
    case 315: return PB_START;  /* BTN_START */
    case 317: return PB_THUMBL; /* BTN_THUMBL */
    case 704: return PB_DL;     /* BTN_TRIGGER_HAPPY1..4: the d-pad as buttons (xpad) */
    case 705: return PB_DR;
    case 706: return PB_DU;
    case 707: return PB_DD;
    }
    return -1;
}

/* a key press in the log (which codes a pad sends on a box) */
static void key_log(int32_t kc, int32_t sc, int32_t src, int used) {
    LOG("key: code %d scan %d source 0x%x -> %s", kc, sc, (unsigned)src, used ? "game" : "android");
}

static f32 dead(f32 v) { return (v > -0.15f && v < 0.15f) ? 0.0f : CLAMP(v, -1.0f, 1.0f); }

static int32_t on_input(struct android_app *app, AInputEvent *e) {
    (void)app;
    int32_t src = AInputEvent_getSource(e);
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_MOTION && !is_pad(src) && (src & AINPUT_SOURCE_CLASS_POINTER) == 0 &&
        (src & AINPUT_SOURCE_TOUCHSCREEN) != AINPUT_SOURCE_TOUCHSCREEN)
        return 1; /* (movement from an unknown kind of device: kept from Android - no app opens on a button) */
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        int32_t kc = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
        int down = act == AKEY_EVENT_ACTION_DOWN;
        if (act == AKEY_EVENT_ACTION_MULTIPLE) return 0;
        int32_t sc = AKeyEvent_getScanCode(e);
        int first = down && !AKeyEvent_getRepeatCount(e);
        int b = pad_scan(sc);
        if (b < 0 && (is_pad(src) || (kc >= AKEYCODE_BUTTON_A && kc <= AKEYCODE_BUTTON_MODE))) b = pad_button(kc);
        if (b >= 0) {
            g_pb[b] = (u8)down;
            if (first) g_any = 1, key_log(kc, sc, src, 1);
            g_pad_seen = 1;
            g_ctrl = CTRL_PAD;
            return 1;
        }
        if (is_pad(src) && kc != AKEYCODE_VOLUME_UP && kc != AKEYCODE_VOLUME_DOWN && kc != AKEYCODE_VOLUME_MUTE && kc != AKEYCODE_HOME) {
            if (first) key_log(kc, sc, src, 1); /* (a pad key the game has no use for: kept from Android all the same) */
            return 1;
        }
        if (!game_key(kc) || kc < 0 || kc >= (int32_t)sizeof g_key) {
            if (first) key_log(kc, sc, src, 0);
            return 0;
        }
        if (first) key_log(kc, sc, src, 1);
        g_key[kc] = (u8)down;
        if (down && !AKeyEvent_getRepeatCount(e)) g_any = 1;
        if (kc >= AKEYCODE_A && kc <= AKEYCODE_Z) g_ctrl = CTRL_KEYBOARD;
        return 1;
    }
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_MOTION && is_pad(src)) {
        static const int32_t ax[8] = {AMOTION_EVENT_AXIS_X, AMOTION_EVENT_AXIS_Y, AMOTION_EVENT_AXIS_Z, AMOTION_EVENT_AXIS_RZ,
                                      AMOTION_EVENT_AXIS_LTRIGGER, AMOTION_EVENT_AXIS_RTRIGGER, AMOTION_EVENT_AXIS_HAT_X,
                                      AMOTION_EVENT_AXIS_HAT_Y};
        for (int i = 0; i < 8; i++) g_ax[i] = AMotionEvent_getAxisValue(e, ax[i], 0);
        /* (some pads report the triggers as gas / brake instead) */
        g_ax[4] = MAX(g_ax[4], AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_BRAKE, 0));
        g_ax[5] = MAX(g_ax[5], AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_GAS, 0));
        g_pad_seen = 1;
        if (dead(g_ax[0]) || dead(g_ax[1]) || dead(g_ax[2]) || dead(g_ax[3]) || g_ax[4] > 0.1f || g_ax[5] > 0.1f) g_ctrl = CTRL_PAD;
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- EGL */
static int g_show_on; /* the loading slideshow's thread runs (it draws in the window) */
static pthread_mutex_t g_show_mx = PTHREAD_MUTEX_INITIALIZER; /* held while it draws a picture */
static void surface_make(void) {
    if (g_surf != EGL_NO_SURFACE || !g_app->window || g_dpy == EGL_NO_DISPLAY) return;
    ANativeWindow_setBuffersGeometry(g_app->window, g_w, g_h, g_visual);
    g_surf = eglCreateWindowSurface(g_dpy, g_cfg, g_app->window, NULL);
    if (g_surf == EGL_NO_SURFACE) {
        LOG("egl: window surface failed (0x%x)", eglGetError());
        return;
    }
    if (g_show_on) return; /* (the loading slideshow's thread takes it) */
    eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx);
    eglSwapInterval(g_dpy, 1);
}
static void surface_drop(void) {
    if (g_surf == EGL_NO_SURFACE) return;
    pthread_mutex_lock(&g_show_mx); /* (not in the middle of the slideshow's picture) */
    if (!g_show_on) eglMakeCurrent(g_dpy, g_pbuf, g_pbuf, g_ctx); /* (the context stays: textures and buffers survive the background) */
    eglDestroySurface(g_dpy, g_surf);
    g_surf = EGL_NO_SURFACE;
    pthread_mutex_unlock(&g_show_mx);
}

static void on_cmd(struct android_app *app, int32_t cmd) {
    (void)app;
    switch (cmd) {
    case APP_CMD_INIT_WINDOW: surface_make(); break;
    case APP_CMD_TERM_WINDOW: surface_drop(); break;
    case APP_CMD_GAINED_FOCUS: g_focused = 1; break;
    case APP_CMD_LOST_FOCUS:
        g_focused = 0;
        memset(g_pb, 0, sizeof g_pb), memset(g_ax, 0, sizeof g_ax), memset(g_key, 0, sizeof g_key);
        break;
    case APP_CMD_RESUME: g_resumed = 1; android_audio_suspend(0); break;
    case APP_CMD_PAUSE: g_resumed = 0; android_audio_suspend(1); break;
    case APP_CMD_DESTROY: g_quit = 1; break;
    }
}

/* handles what is waiting; wait = block till something comes */
static void pump(int wait) {
    int events;
    struct android_poll_source *s;
    while (ALooper_pollOnce(wait ? -1 : 0, NULL, &events, (void **)&s) >= 0) {
        if (s) s->process(g_app, s);
        if (g_app->destroyRequested) { g_quit = 1; break; }
        if (wait) break;
    }
}

/* ---------------------------------------------------------------- start */
static void read_env(void) { /* env.txt in the files folder: KEY=VALUE lines become the environment (test hooks) */
    char pv[PROP_VALUE_MAX] = "", *pe; /* (and one from adb, where that folder is closed: setprop debug.brw.env KEY=VALUE) */
    if (__system_property_get("debug.brw.env", pv) > 0 && (pe = strchr(pv, '='))) *pe = 0, setenv(pv, pe + 1, 1);
    char path[600], line[600];
    snprintf(path, sizeof path, "%s/env.txt", g_android_files);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        char *v = eq + 1;
        v[strcspn(v, "\r\n")] = 0;
        setenv(line, v, 1);
    }
    fclose(f);
}

void android_main(struct android_app *app) {
    g_app = app;
    app->onAppCmd = on_cmd;
    app->onInputEvent = on_input;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON, 0); /* (no screen saver while playing) */
    const char *dir = app->activity->externalDataPath ? app->activity->externalDataPath : app->activity->internalDataPath;
    snprintf(g_android_files, sizeof g_android_files, "%s", dir ? dir : ".");
    read_env();
    setenv("BRW_FILES", g_android_files, 1);
    static char a0[] = "brw", a1[] = "-skipToGame";
    char *argv[3] = {a0, getenv("BRW_SKIPTITLE") ? a1 : NULL, NULL};
    int rc = main(argv[1] ? 2 : 1, argv);
    __android_log_print(ANDROID_LOG_INFO, "brw", "the game ended (%d)", rc);
    ANativeActivity_finish(app->activity);
    while (!app->destroyRequested) pump(1);
    exit(0); /* (a new start must not find this run's static data: the process may be kept) */
}

int plat_init(const char *title, int w, int h) {
    (void)title, (void)w, (void)h;
    g_t0 = plat_time();
    g_test = getenv("BRW_SHOT") != NULL;
    if (!g_test || getenv("BRW_LOGROLL")) {
        char path[600], old[600];
        snprintf(path, sizeof path, "%s/log.txt", g_android_files);
        snprintf(old, sizeof old, "%s/log_old.txt", g_android_files);
        log_rolling(path, old);
    }
    LOG("Android: files %s", g_android_files);
    g_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(g_dpy, NULL, NULL);
    for (int depth = 24; depth >= 16; depth -= 8) {
        const EGLint attr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
                               EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, depth, EGL_NONE};
        EGLint n = 0;
        if (eglChooseConfig(g_dpy, attr, &g_cfg, 1, &n) && n > 0) break;
        if (depth == 16) { LOG("egl: no config"); return 0; }
    }
    eglGetConfigAttrib(g_dpy, g_cfg, EGL_NATIVE_VISUAL_ID, &g_visual);
    const EGLint cattr[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    g_ctx = eglCreateContext(g_dpy, g_cfg, EGL_NO_CONTEXT, cattr);
    const EGLint pattr[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    g_pbuf = eglCreatePbufferSurface(g_dpy, g_cfg, pattr);
    if (g_ctx == EGL_NO_CONTEXT || !eglMakeCurrent(g_dpy, g_pbuf, g_pbuf, g_ctx)) {
        LOG("egl: context failed (0x%x)", eglGetError());
        return 0;
    }
    /* the size we draw at: 1080p, a Mali-400 class GPU (the first Mi Box S) 720p; BRW_RES=WxH decides */
    const char *gpu = (const char *)glGetString(GL_RENDERER);
    const char *res = getenv("BRW_RES");
    int rw = 0, rh = 0;
    if (res && sscanf(res, "%dx%d", &rw, &rh) == 2 && rw >= 320 && rh >= 240 && rw <= 3840 && rh <= 2160) g_w = rw, g_h = rh;
    else if (gpu && (strstr(gpu, "Mali-4") || strstr(gpu, "Mali-3"))) g_w = 1280, g_h = 720;
    else g_w = 1920, g_h = 1080;
    if (g_test) g_w = 1280, g_h = 720;
    LOG("Android: GPU %s, drawing %dx%d", gpu ? gpu : "?", g_w, g_h);
    while (!g_quit && g_surf == EGL_NO_SURFACE) pump(1); /* (the window comes a moment after the start) */
    return !g_quit;
}

/* ---------------------------------------------------------------- the loading slideshow */
static int g_load_started, g_show_done, g_show_n, g_show_w, g_show_h, g_show_frames;
static u32 g_show_tex;
static double g_show_per, g_show_worst;
unsigned char *plat_jpeg_rgb(const unsigned char *jpg, int len, int w, int h); /* (jpeg_pc.c) */
static int show_load(int k) {
    char path[700];
    snprintf(path, sizeof path, "%s/load/pc_%d.brl", plat_data_root(), k);
    u32 base, fsize;
    FILE *f = arena_fopen(path, &base, &fsize);
    if (!f) return 0;
    u8 hd[16];
    int ok = fread(hd, 1, 16, f) == 16 && !memcmp(hd, "BRL2", 4) && hd[8] == 3;
    int w = ok ? hd[4] | hd[5] << 8 : 0, h = ok ? hd[6] | hd[7] << 8 : 0;
    u8 *px = NULL;
    if (ok && w > 0 && h > 0 && w <= 4096 && h <= 4096) {
        long n = (long)fsize - 16;
        u8 *jpg = n > 0 ? malloc((size_t)n) : NULL;
        fseek(f, (long)base + 16, SEEK_SET);
        if (jpg && fread(jpg, 1, (size_t)n, f) == (size_t)n) px = plat_jpeg_rgb(jpg, (int)n, w, h);
        free(jpg);
    }
    fclose(f);
    if (!px) return 0;
    u8 *rgba = malloc((size_t)w * h * 4);
    if (rgba) {
        for (long i = 0; i < (long)w * h; i++) rgba[i * 4] = px[i * 3], rgba[i * 4 + 1] = px[i * 3 + 1], rgba[i * 4 + 2] = px[i * 3 + 2], rgba[i * 4 + 3] = 255;
        if (g_show_tex) glDeleteTextures(1, (GLuint *)&g_show_tex);
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); /* (not a power of two) */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        g_show_tex = t;
        g_show_w = w, g_show_h = h;
    }
    free(rgba);
    free(px);
    return g_show_tex != 0;
}
/* The show runs on a thread of its own with its own GL context (sharing nothing with the game's: the loading uploads
 * textures all the time): the slow zoom stays smooth however long a step of the loading takes. While it runs the window is the
 * thread's; the game's context stands on the 1x1 surface. g_show_mx: held for a whole picture, so the window can't go meanwhile. */
static pthread_t g_show_th;
static volatile int g_show_stop;
static EGLContext g_show_ctx = EGL_NO_CONTEXT;
static EGLSurface g_show_pb = EGL_NO_SURFACE;

static GLuint show_shader(GLenum kind, const char *src) {
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    return s;
}
static void *show_thread(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)gettid(), -8); /* (before the loading: it needs little) */
    EGLSurface cur = g_show_pb;
    eglMakeCurrent(g_dpy, g_show_pb, g_show_pb, g_show_ctx);
    GLuint pr = glCreateProgram();
    glAttachShader(pr, show_shader(GL_VERTEX_SHADER, "attribute vec4 p; varying mediump vec2 t; void main() { gl_Position = vec4(p.xy, 0.0, 1.0); t = p.zw; }"));
    glAttachShader(pr, show_shader(GL_FRAGMENT_SHADER, "precision mediump float; varying mediump vec2 t; uniform sampler2D s; uniform float b; void main() { gl_FragColor = vec4(texture2D(s, t).rgb * b, 1.0); }"));
    glBindAttribLocation(pr, 0, "p");
    glLinkProgram(pr);
    glUseProgram(pr);
    GLint ub = glGetUniformLocation(pr, "b");
    glEnableVertexAttribArray(0);
    double t0 = 0;
    int cur_k = -1, frames = 0;
    double worst = 0, last = 0;
    while (!g_show_stop) {
        pthread_mutex_lock(&g_show_mx);
        if (g_surf == EGL_NO_SURFACE) {
            if (cur != g_show_pb) eglMakeCurrent(g_dpy, g_show_pb, g_show_pb, g_show_ctx), cur = g_show_pb;
            pthread_mutex_unlock(&g_show_mx);
            usleep(20000);
            continue;
        }
        if (cur != g_surf) eglMakeCurrent(g_dpy, g_surf, g_surf, g_show_ctx), eglSwapInterval(g_dpy, 1), cur = g_surf;
        double now = plat_time();
        if (t0 <= 0) t0 = now;
        int k;
        float zoom, bright;
        ls_at(now - t0, g_show_per, g_show_n, &k, &zoom, &bright);
        if (k != cur_k) { /* (read between two pictures, in the dark; the show's clock waits for it) */
            show_load(k);
            cur_k = k;
            t0 += plat_time() - now;
            now = plat_time();
            ls_at(now - t0, g_show_per, g_show_n, &k, &zoom, &bright);
            last = 0;
        }
        if (now - t0 < LS_FADE) bright = 1.0f; /* (the first picture is there at once - no fade in) */
        bright *= ls_out(now);
        glViewport(0, 0, g_w, g_h);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (g_show_tex) {
            /* the same window as ls_window's, in floats: it moves by less than a picture pixel each time */
            f32 sx = (f32)g_show_w / g_w, sy = (f32)g_show_h / g_h, sc = MIN(sx, sy) / zoom;
            f32 hu = 0.5f * g_w * sc / g_show_w, hv = 0.5f * g_h * sc / g_show_h;
            const GLfloat v[16] = {-1, -1, 0.5f - hu, 0.5f + hv, 1, -1, 0.5f + hu, 0.5f + hv, -1, 1, 0.5f - hu, 0.5f - hv, 1, 1, 0.5f + hu, 0.5f - hv};
            glBindTexture(GL_TEXTURE_2D, g_show_tex);
            glUniform1f(ub, bright);
            glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, v);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        eglSwapBuffers(g_dpy, cur);
        pthread_mutex_unlock(&g_show_mx);
        if (last > 0) worst = MAX(worst, now - last);
        last = now;
        frames++;
        usleep(1000); /* (room for the window's own events between two pictures) */
    }
    if (g_show_tex) glDeleteTextures(1, (GLuint *)&g_show_tex);
    g_show_tex = 0;
    eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    g_show_frames = frames, g_show_worst = worst;
    return NULL;
}
static void show_begin(void) {
    char path[700];
    for (g_show_n = 0; g_show_n < LS_MAX; g_show_n++) {
        snprintf(path, sizeof path, "%s/load/pc_%d.brl", plat_data_root(), g_show_n);
        if (!arena_file_there(path)) break;
    }
    if (!g_show_n || g_test) return;
    snprintf(path, sizeof path, "%s/loadtime.txt", g_android_files);
    double last = ls_last_time(path, 8.0);
    g_show_per = last / g_show_n < LS_MIN_PER ? LS_MIN_PER : last / g_show_n;
    const EGLint cattr[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE}, pattr[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    g_show_ctx = eglCreateContext(g_dpy, g_cfg, EGL_NO_CONTEXT, cattr);
    g_show_pb = eglCreatePbufferSurface(g_dpy, g_cfg, pattr);
    if (g_show_ctx == EGL_NO_CONTEXT || g_show_pb == EGL_NO_SURFACE) return;
    eglMakeCurrent(g_dpy, g_pbuf, g_pbuf, g_ctx); /* (the window is the show's now) */
    g_show_stop = 0;
    g_show_on = pthread_create(&g_show_th, NULL, show_thread, NULL) == 0;
    if (!g_show_on && g_surf != EGL_NO_SURFACE) eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx);
}
/* the show fades out and gives the window back */
static void show_finish(void) {
    if (g_show_on) {
        g_ls_out_t0 = plat_time();
        while (plat_time() - g_ls_out_t0 < LS_OUT + 0.05) { pump(0); usleep(8000); }
        g_show_stop = 1;
        pthread_join(g_show_th, NULL);
        g_show_on = 0;
        LOG("loading show: %d pictures drawn, the longest gap %.0f ms", g_show_frames, g_show_worst * 1000.0);
    }
    if (g_show_ctx != EGL_NO_CONTEXT) eglDestroyContext(g_dpy, g_show_ctx), g_show_ctx = EGL_NO_CONTEXT;
    if (g_show_pb != EGL_NO_SURFACE) eglDestroySurface(g_dpy, g_show_pb), g_show_pb = EGL_NO_SURFACE;
    if (g_surf != EGL_NO_SURFACE) eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx), eglSwapInterval(g_dpy, 1);
}
void plat_log_line(const char *line) {
    __android_log_write(ANDROID_LOG_INFO, "brw", line);
    static double last;
    double now = plat_time();
    if (!g_load_started || g_show_done || g_test || now - last < 1.0 / 30 || pthread_equal(pthread_self(), g_show_th)) return;
    last = now;
    pump(0); /* (Android: input waiting too long while loading = "not responding") */
}
#include "android_import.c" /* (the data from a USB stick: uses this file's window, input and pump) */
void plat_loading_start(void) {
    android_import(); /* (before anything is read from the data) */
    g_t0 = plat_time();
    g_load_started = 1;
    show_begin(); /* (the first picture at once) */
}
static void show_end(void) {
    if (g_show_done || !g_load_started) return;
    snd_stream_stop(1.0f);
    show_finish();
    double secs = plat_time() - g_t0;
    extern double g_io_time;
    extern u32 g_io_files, g_io_kb;
    char extra[96];
    snprintf(extra, sizeof extra, "Android TV: %u files, %u KB, disk %.2f s", (unsigned)g_io_files, (unsigned)g_io_kb, g_io_time);
    LOG("LOAD TIME %.2f s (start -> first frame; %s)", secs, extra);
    if (!g_test) {
        char path[600];
        snprintf(path, sizeof path, "%s/loadtime.txt", g_android_files);
        ls_save_time(path, secs, extra);
    }
    g_show_done = 1;
}

/* ---------------------------------------------------------------- the frame */
void plat_poll(Input *in) {
    pump(0);
    /* in the background (home button, another app): wait - the game stands still meanwhile */
    while (!g_quit && (!g_resumed || g_surf == EGL_NO_SURFACE)) pump(1);
    android_audio_check();
    if (g_quit) in->quit = 1;
    u32 b = 0;
    /* the remote: arrows = menus, OK = A, Back = pause / close (a keyboard: as on the PC) */
#define K(x) g_key[AKEYCODE_##x]
    if (K(DPAD_LEFT)) b |= BTN_LEFT;
    if (K(DPAD_RIGHT)) b |= BTN_RIGHT;
    if (K(DPAD_UP)) b |= BTN_UP;
    if (K(DPAD_DOWN)) b |= BTN_DOWN;
    if (K(DPAD_CENTER) || K(SPACE)) b |= BTN_A;
    if (K(ENTER) || K(MEDIA_PLAY_PAUSE)) b |= BTN_START;
    if (K(BACK) || K(ESCAPE) || K(MENU)) b |= BTN_BACK;
    if (K(SHIFT_LEFT)) b |= BTN_B;
    if (K(E)) b |= BTN_X;
    if (K(Q)) b |= BTN_Y;
    if (K(TAB)) b |= BTN_L;
    if (K(G)) b |= BTN_R;
    if (K(T)) b |= BTN_TAUNT;
    if (K(GRAVE)) b |= BTN_PU;
    if (K(F1)) b |= BTN_HELP;
    if (K(F) || K(CTRL_LEFT)) b |= BTN_FIRE;
    in->lx = (f32)(K(D) - K(A)); /* (the arrows are buttons only, as on the PC: a menu would move twice) */
    in->ly = (f32)(K(W) - K(S));
    in->rx = (f32)(K(L) - K(J));
    in->ry = (f32)(K(I) - K(K));
#undef K
    /* the pad, as the PC's Xbox layout (platform_sdl.c): A hop, B use, Y taunt-key X, X taunt, RT fire / gas,
     * LT run / brake, RB grab, d-pad weapons and power-ups, Start pause, Select help */
    f32 rt = g_ax[5], lt = g_ax[4];
    if (g_pb[PB_A]) b |= BTN_A;
    if (g_pb[PB_B]) b |= BTN_Y;
    if (g_pb[PB_Y]) b |= BTN_X;
    if (g_pb[PB_X]) b |= BTN_TAUNT;
    if (g_pb[PB_START]) b |= BTN_BACK; /* (on the TV Start = the pause menu, never start again) */
    if (g_pb[PB_SELECT]) b |= BTN_HELP; /* (on the TV: Select = the help screen, Start = pause; LB does nothing) */
    if (g_pb[PB_R1]) b |= BTN_R;
    if (g_pb[PB_THUMBL]) b |= BTN_TAUNT;
    if (rt > 0.37f) b |= BTN_FIRE;
    if (lt > 0.37f) b |= BTN_B;
    int dl = g_pb[PB_DL] || g_ax[6] < -0.5f, dr = g_pb[PB_DR] || g_ax[6] > 0.5f;
    int du = g_pb[PB_DU] || g_ax[7] < -0.5f, dd = g_pb[PB_DD] || g_ax[7] > 0.5f;
    if (dl) b |= BTN_LEFT | BTN_WPN_PREV;
    if (dr) b |= BTN_RIGHT | BTN_L;
    if (du) b |= BTN_UP | BTN_PU;
    if (dd) b |= BTN_DOWN | BTN_PU_PREV;
    f32 lx = dead(g_ax[0]), ly = -dead(g_ax[1]), rx = dead(g_ax[2]), ry = -dead(g_ax[3]);
    if (lx || ly) in->lx = lx, in->ly = ly;
    if (rx || ry) in->rx = rx, in->ry = ry;
    in->triggers = g_pad_seen && g_ctrl == CTRL_PAD;
    in->gas = in->triggers && rt > 0.08f ? MIN(1.0f, rt) : 0.0f;
    in->rev = in->triggers && lt > 0.08f ? MIN(1.0f, lt) : 0.0f;
    static u32 prev;
    if (g_test) {
        b = 0;
        in->lx = in->ly = in->rx = in->ry = in->gas = in->rev = 0;
        in->triggers = 0;
    }
    in->pressed = b & ~prev;
    in->held = b;
    prev = b;
    in->any = (g_any || in->pressed) && !g_test;
    g_any = 0;
}

int plat_ctrl(void) { return g_ctrl; }
void plat_rumble(f32 strength, f32 seconds) { (void)strength, (void)seconds; } /* (a NativeActivity has no vibrator access without Java) */
void plat_swap(void) {
    show_end();
    if (g_surf != EGL_NO_SURFACE) eglSwapBuffers(g_dpy, g_surf);
}
double plat_time(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}
void plat_size(int *w, int *h) { *w = g_w, *h = g_h; }
void plat_set_title(const char *t) { (void)t; }
const char *plat_data_root(void) {
    const char *e = getenv("BRW_DATA");
    return e && *e ? e : g_android_data[0] ? g_android_data : g_android_files;
}
void *plat_big_alloc(size_t size) { return malloc(size); }
size_t plat_big_avail(void) { return (size_t)1 << 30; }
const char *plat_mem_note(void) { return ""; }
void *plat_small_alloc(size_t size) { return malloc(size); }
const char *plat_getenv(const char *name) { return getenv(name); }
/* the game's own update (net/update.c): the APK to the system's installer through android/java/.../Updater.java */
static jclass updater_class(JNIEnv *env) {
    static jclass cls;
    if (cls || !env) return cls;
    jobject act = g_app->activity->clazz;
    jclass ac = (*env)->GetObjectClass(env, act);
    jmethodID gl = (*env)->GetMethodID(env, ac, "getClassLoader", "()Ljava/lang/ClassLoader;"); /* (FindClass knows only the system's here) */
    jobject cl = gl ? (*env)->CallObjectMethod(env, act, gl) : NULL;
    jclass clc = cl ? (*env)->GetObjectClass(env, cl) : NULL;
    jmethodID lc = clc ? (*env)->GetMethodID(env, clc, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;") : NULL;
    jstring n = (*env)->NewStringUTF(env, "com.redbeardracers.game.Updater");
    jobject c = lc ? (*env)->CallObjectMethod(env, cl, lc, n) : NULL;
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), c = NULL;
    if (c) cls = (*env)->NewGlobalRef(env, c);
    return cls;
}
int plat_apk_install(const char *apk) {
    JNIEnv *env = jni_env();
    jclass c = updater_class(env);
    jmethodID m = c ? (*env)->GetStaticMethodID(env, c, "install", "(Landroid/content/Context;Ljava/lang/String;)Z") : NULL;
    int ok = m && (*env)->CallStaticBooleanMethod(env, c, m, g_app->activity->clazz, (*env)->NewStringUTF(env, apk));
    if (env && (*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), ok = 0;
    LOG("update: the installer %s", ok ? "has the APK" : "failed");
    return ok;
}
int plat_apk_state(void) {
    JNIEnv *env = jni_env();
    jclass c = updater_class(env);
    jfieldID f = c ? (*env)->GetStaticFieldID(env, c, "state", "I") : NULL;
    return f ? (*env)->GetStaticIntField(env, c, f) : -1;
}
void plat_text_mode(int on) { (void)on; }
u32 plat_text_char(void) { return 0; }
int plat_cheat(void) { return 0; }
void plat_shutdown(void) {
    if (g_dpy != EGL_NO_DISPLAY) {
        eglMakeCurrent(g_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g_surf != EGL_NO_SURFACE) eglDestroySurface(g_dpy, g_surf);
        if (g_pbuf != EGL_NO_SURFACE) eglDestroySurface(g_dpy, g_pbuf);
        if (g_ctx != EGL_NO_CONTEXT) eglDestroyContext(g_dpy, g_ctx);
        eglTerminate(g_dpy);
    }
    g_dpy = EGL_NO_DISPLAY, g_surf = g_pbuf = EGL_NO_SURFACE, g_ctx = EGL_NO_CONTEXT;
}

int plat_bg_run(void (*fn)(void *), void *arg) {
    fn(arg);
    return 1;
}
int plat_bg_busy(void) { return 0; }
void plat_bg_wait(void) {}
