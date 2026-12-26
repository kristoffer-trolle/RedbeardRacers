/* PC platform: SDL2 window + OpenGL 2.1 compatibility context (fixed function). */
#include <math.h>
#include <SDL2/SDL.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "../core/arena.h"
#include "../audio/audio.h"
#include "loadshow.h"
#include "../render/gfx.h"
#include <SDL2/SDL_opengl.h>

static SDL_Window *g_win;
static SDL_GLContext g_gl;
static SDL_GameController *g_pad;
static int g_ctrl = CTRL_KEYBOARD;
static u32 g_prev;
static int g_test; /* automated test run: never steal focus, ignore real input */

/* The loading slideshow (loadshow.h) on the PC (16-12: "an old PC may load slowly"): no thread - the GL
 * context is the loading's - so it gets a turn at each log line (plat_log_line) once the loading has taken LS_PC_AFTER
 * seconds (a fast PC never sees it), at most 30 times a second, never while a display list is being recorded. The
 * picture is a GL texture (bilinear zoom for free); the state is saved and restored around it. Not in test runs. */
#define LS_PC_AFTER 0.5
static double g_t0, g_show_last_draw, g_show_per;
char g_plat_lang[4]; /* (platform.h; the PC shows the slideshow only) */
static int g_load_started; /* 21-12: plat_loading_start has run (the language menu's frames come before it) */
static int g_show_state; /* (0 not yet, 1 showing, 2 no pictures, 3 the game has started) */
static int g_show_n, g_show_cur = -1, g_show_w, g_show_h;
static GLuint g_show_tex;
unsigned char *plat_jpeg_rgb(const unsigned char *jpg, int len, int w, int h); /* (jpeg_pc.c) */
static int show_pc_load(int k) {
    char path[1024];
    snprintf(path, sizeof path, "%s/load/pc_%d.brl", plat_data_root(), k);
    u32 base, fsize;
    FILE *f = arena_fopen(path, &base, &fsize);
    if (!f) return 0;
    u8 hd[16];
    int ok = fread(hd, 1, 16, f) == 16 && !memcmp(hd, "BRL2", 4) && (hd[8] == 0 || hd[8] == 3);
    int w = ok ? hd[4] | hd[5] << 8 : 0, h = ok ? hd[6] | hd[7] << 8 : 0;
    ok = ok && w > 0 && h > 0 && w <= 4096 && h <= 4096;
    u8 *px = NULL;
    if (ok && hd[8] == 3) { /* (22-12: JPEG - loadscreens.py) */
        long n = (long)fsize - 16;
        u8 *jpg = n > 0 ? malloc((size_t)n) : NULL;
        fseek(f, (long)base + 16, SEEK_SET);
        if (jpg && fread(jpg, 1, (size_t)n, f) == (size_t)n) px = plat_jpeg_rgb(jpg, (int)n, w, h);
        free(jpg);
        ok = px != NULL;
    } else if (ok) {
        px = malloc((size_t)w * h * 3);
        ok = px && fread(px, 3, (size_t)w * h, f) == (size_t)w * h;
    }
    fclose(f);
    if (ok) {
        GLint old;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &old);
        if (!g_show_tex) glGenTextures(1, &g_show_tex);
        glBindTexture(GL_TEXTURE_2D, g_show_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, (GLuint)old);
        g_show_w = w, g_show_h = h;
    }
    free(px);
    return ok;
}
static void show_pc_tick(void) {
    static int forced = -1; /* (test: BRW_LOADSHOW=1 shows it in a test run too, from the start) */
    if (forced < 0) forced = getenv("BRW_LOADSHOW") != NULL;
    if (g_show_state >= 2 || (g_test && !forced) || !g_win || !g_load_started) return; /* (2 none, 3 the game has started: never again) */
    double now = plat_time();
    if ((!forced && now - g_t0 < LS_PC_AFTER) || now - g_show_last_draw < 1.0 / 30) return;
    GLint list = 0;
    glGetIntegerv(GL_LIST_INDEX, &list);
    if (list) return;
    if (g_show_state == 0) {
        char path[1024];
        for (g_show_n = 0; g_show_n < LS_MAX; g_show_n++) {
            snprintf(path, sizeof path, "%s/load/pc_%d.brl", plat_data_root(), g_show_n);
            if (!arena_file_there(path)) break;
        }
        g_show_state = g_show_n ? 1 : 2;
        if (!g_show_n) return;
        char *bp = SDL_GetBasePath();
        snprintf(path, sizeof path, "%sloadtime.txt", bp ? bp : "");
        if (bp) SDL_free(bp);
        double last = ls_last_time(path, 3.0);
        g_show_per = last / g_show_n < LS_MIN_PER ? LS_MIN_PER : last / g_show_n;
        g_show_last_draw = now; /* (the show's clock starts here) */
    }
    static double t_show0;
    if (!t_show0) t_show0 = now;
    int k;
    float zoom, bright;
    ls_at(now - t_show0, g_show_per, g_show_n, &k, &zoom, &bright);
    bright *= ls_out(now);
    if (k != g_show_cur) g_show_cur = show_pc_load(k) ? k : -1;
    g_show_last_draw = now;
    if (g_show_cur < 0) return;
    int ww, wh;
    SDL_GL_GetDrawableSize(g_win, &ww, &wh);
    long x0, y0, st;
    ls_window(g_show_w, g_show_h, ww, wh, zoom, &x0, &y0, &st);
    float u0 = x0 / 65536.0f / g_show_w, v0 = y0 / 65536.0f / g_show_h;
    float u1 = (x0 + (long)ww * st) / 65536.0f / g_show_w, v1 = (y0 + (long)wh * st) / 65536.0f / g_show_h;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    for (int m = 0; m < 3; m++) {
        glMatrixMode(m == 0 ? GL_PROJECTION : m == 1 ? GL_MODELVIEW : GL_TEXTURE);
        glPushMatrix();
        glLoadIdentity();
    }
    glViewport(0, 0, ww, wh);
    glDisable(GL_DEPTH_TEST), glDisable(GL_FOG), glDisable(GL_LIGHTING), glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND), glDisable(GL_CULL_FACE), glDisable(GL_SCISSOR_TEST);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_show_tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glColor4f(bright, bright, bright, 1);
    glBegin(GL_QUADS); /* (picture rows top first: v0 at the top of the screen) */
    glTexCoord2f(u0, v1), glVertex2f(-1, -1);
    glTexCoord2f(u1, v1), glVertex2f(1, -1);
    glTexCoord2f(u1, v0), glVertex2f(1, 1);
    glTexCoord2f(u0, v0), glVertex2f(-1, 1);
    glEnd();
    for (int m = 2; m >= 0; m--) {
        glMatrixMode(m == 0 ? GL_PROJECTION : m == 1 ? GL_MODELVIEW : GL_TEXTURE);
        glPopMatrix();
    }
    glPopAttrib();
    const char *shot = getenv("BRW_LOADSHOW_SHOT"); /* (test: the first slideshow frame as a TGA) */
    static int shot_done;
    if (shot && !shot_done && bright > 0.2f) {
        shot_done = 1;
        u8 *px = malloc((size_t)ww * wh * 4);
        FILE *f = px ? fopen(shot, "wb") : NULL;
        if (f) {
            glReadPixels(0, 0, ww, wh, GL_BGRA, GL_UNSIGNED_BYTE, px);
            u8 hd[18] = {0, 0, 2};
            hd[12] = (u8)ww, hd[13] = (u8)(ww >> 8), hd[14] = (u8)wh, hd[15] = (u8)(wh >> 8), hd[16] = 32;
            fwrite(hd, 1, 18, f);
            fwrite(px, 4, (size_t)ww * wh, f);
            fclose(f);
        }
        free(px);
    }
    SDL_GL_SwapWindow(g_win);
    SDL_PumpEvents(); /* (Windows: "not responding" otherwise) */
}
void plat_log_line(const char *line) {
    (void)line; /* (no log text on the screen: brw_log.txt) */
    show_pc_tick();
}
/* the first frame: the load time to loadtime.txt by the exe, the slideshow's texture goes */
static void show_pc_end(void) {
    if (g_show_state == 3 || !g_load_started) return;
    snd_stream_stop(1.0f); /* (the loading song fades out) */
    if (g_show_state == 1 && !g_test) { /* 18-12: the picture fades to black (the title screen then fades in from black) */
        g_ls_out_t0 = plat_time();
        while (plat_time() - g_ls_out_t0 < LS_OUT + 0.05) { show_pc_tick(); SDL_Delay(8); }
    }
    double secs = plat_time() - g_t0;
    extern double g_io_time;
    extern u32 g_io_files, g_io_kb;
    char extra[96];
    snprintf(extra, sizeof extra, "PC: %u files, %u KB, disk %.2f s%s", (unsigned)g_io_files, (unsigned)g_io_kb, g_io_time,
             g_show_state == 1 ? ", slideshow vist" : "");
    LOG("LOAD TIME %.2f s (start -> first frame; %s)", secs, extra);
    if (!g_test) {
        char *bp = SDL_GetBasePath(), path[1024];
        snprintf(path, sizeof path, "%sloadtime.txt", bp ? bp : "");
        if (bp) SDL_free(bp);
        ls_save_time(path, secs, extra);
    }
    if (g_show_tex) glDeleteTextures(1, &g_show_tex);
    g_show_tex = 0;
    g_show_state = 3;
}

int plat_init(const char *title, int w, int h) {
    g_t0 = plat_time();
    g_test = getenv("BRW_SHOT") != NULL;
    if (g_test) SDL_SetHint(SDL_HINT_WINDOW_NO_ACTIVATION_WHEN_SHOWN, "1");
    /* round 38: the pad keeps working when another window takes the focus (a pop-up): by default SDL then reads it as
     * all released - the player could not get out of the car nor use Start after a while */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!g_test || getenv("BRW_LOGROLL")) { /* real play (or BRW_LOGROLL: test it): a log file by the exe (what happened before a rare fault) */
        char *bp = SDL_GetBasePath(), path[1024];
        char old[1024];
        snprintf(path, sizeof path, "%sbrw_log.txt", bp ? bp : "");
        snprintf(old, sizeof old, "%sbrw_log_old.txt", bp ? bp : "");
        if (bp) SDL_free(bp);
        log_rolling(path, old); /* (16-12: at most 2 x 50 KB, base.h) */
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        LOG("SDL_Init: %s", SDL_GetError());
        return 0;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    int full = !g_test && !getenv("BRW_WINDOW"); /* starts in full screen (Alt+Enter: a window); the dev build in a window */
#ifdef BRW_DEV
    full = 0;
#endif
    g_win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (g_test ? SDL_WINDOW_HIDDEN : 0) | (full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (full) SDL_ShowCursor(SDL_DISABLE);
    /* test runs (BRW_SHOT) render into a hidden window: nothing pops up on the player's screen */
    if (g_win) g_gl = SDL_GL_CreateContext(g_win);
    if (!g_win || !g_gl) {
        LOG("window/GL: %s", SDL_GetError());
        return 0;
    }
    gfx_init(g_test);
    return 1;
}

/* 21-12: after the language menu - the load time (and the slideshow's first wait) is measured from here */
void plat_fullscreen(int on) {
    if (!g_win || on == ((SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0)) return;
    SDL_SetWindowFullscreen(g_win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    SDL_ShowCursor(on ? SDL_DISABLE : SDL_ENABLE); /* no Windows mouse pointer over the game in full screen */
}
void plat_loading_start(void) { g_t0 = plat_time(); g_load_started = 1; }

static f32 axis(Sint16 v) {
    f32 f = v / 32767.0f;
    return (f > -0.15f && f < 0.15f) ? 0.0f : CLAMP(f, -1.0f, 1.0f);
}

static u32 g_typed[8];
static int g_cheat;
int plat_cheat(void) {
    int c = g_cheat;
    g_cheat = 0;
    return c;
}
/* round 71: typing text (the sign's keyboard) - letters go to a queue instead of the game keys and the secret words */
static int g_textmode;
static u32 g_tq[16];
static int g_tqn;
void plat_text_mode(int on) {
    if (on == g_textmode) return;
    g_textmode = on;
    g_tqn = 0;
    memset(g_typed, 0, sizeof g_typed);
    if (on) SDL_StartTextInput();
    else SDL_StopTextInput();
}
u32 plat_text_char(void) {
    if (!g_tqn) return 0;
    u32 c = g_tq[0];
    memmove(g_tq, g_tq + 1, (size_t)--g_tqn * sizeof g_tq[0]);
    return c;
}
static void tq_push(u32 c) { if (g_tqn < 16) g_tq[g_tqn++] = c; }

void plat_poll(Input *in) {
    SDL_Event e;
    int any_down = 0;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) in->quit = 1;
        if ((e.type == SDL_KEYDOWN && !e.key.repeat) || e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_JOYBUTTONDOWN || e.type == SDL_MOUSEBUTTONDOWN)
            any_down = 1;
        if (g_textmode && e.type == SDL_TEXTINPUT) { /* (UTF-8: Danish letters come as two bytes) */
            const unsigned char *t = (const unsigned char *)e.text.text;
            while (*t) {
                u32 c = *t++;
                if (c >= 0xC0 && (*t & 0xC0) == 0x80) c = ((c & 0x1F) << 6) | (*t++ & 0x3F);
                else if (c >= 0x80) continue;
                tq_push(c);
            }
        }
        if (g_textmode && e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_BACKSPACE) tq_push('\b');
        if (e.type == SDL_KEYDOWN && !e.key.repeat && !g_textmode) { /* the last letters typed, for the secret words (plat_cheat) */
            static const u32 w2[] = {'r', 0xF8, 'd', 's', 'k', 0xE6, 'g'};
            u32 c = (u32)e.key.keysym.sym;
            memmove(g_typed, g_typed + 1, sizeof g_typed - sizeof g_typed[0]);
            g_typed[7] = c;
            static const u32 w3[] = {'p', 'i', 'r', 'a', 't'};
            if (!memcmp(g_typed + 1, w2, sizeof w2)) { g_cheat = 1; memset(g_typed, 0, sizeof g_typed); }
            else if (!memcmp(g_typed + 3, w3, sizeof w3)) { g_cheat = 2; memset(g_typed, 0, sizeof g_typed); }
        }
        if (e.type == SDL_WINDOWEVENT && (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST || e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED))
            LOG("window focus %s (t %u s)", e.window.event == SDL_WINDOWEVENT_FOCUS_LOST ? "lost" : "back", SDL_GetTicks() / 1000);
        if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED)
            LOG("controller %s (device %d, t %u s)", e.type == SDL_CONTROLLERDEVICEADDED ? "added" : "removed", e.cdevice.which, SDL_GetTicks() / 1000);
        /* a pad plugged in (SDL also sends this at start-up for pads already connected): Xbox 360/One via XInput */
        if (e.type == SDL_CONTROLLERDEVICEADDED && !g_pad && (g_pad = SDL_GameControllerOpen(e.cdevice.which))) {
            LOG("controller: %s", SDL_GameControllerName(g_pad));
            g_ctrl = CTRL_PAD; /* (CTRL_GC once a GameCube pad is used) */
        }
        if (e.type == SDL_CONTROLLERDEVICEREMOVED && g_pad &&
            e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pad))) {
            SDL_GameControllerClose(g_pad);
            g_pad = NULL;
            g_ctrl = CTRL_KEYBOARD;
            for (int i = 0; i < SDL_NumJoysticks(); i++) /* another pad still there? */
                if (SDL_IsGameController(i) && (g_pad = SDL_GameControllerOpen(i))) { g_ctrl = CTRL_PAD; break; }
        }
    }
    const u8 *k = SDL_GetKeyboardState(NULL);
    { /* Alt+Enter: fullscreen on/off */
        static int was;
        int now = k[SDL_SCANCODE_RETURN] && (k[SDL_SCANCODE_LALT] || k[SDL_SCANCODE_RALT]);
        if (now && !was && g_win) {
            gfx_step(GFX_FULL, 1);
        }
        was = now;
    }
    u32 b = 0;
    if (k[SDL_SCANCODE_SPACE]) b |= BTN_A;
    if (k[SDL_SCANCODE_LSHIFT]) b |= BTN_B;
    if (k[SDL_SCANCODE_E]) b |= BTN_X;
    if (k[SDL_SCANCODE_Q]) b |= BTN_Y;
    if (k[SDL_SCANCODE_RETURN] && !k[SDL_SCANCODE_LALT] && !k[SDL_SCANCODE_RALT]) b |= BTN_START;
    if (k[SDL_SCANCODE_ESCAPE]) b |= BTN_BACK;
    if (k[SDL_SCANCODE_LEFT]) b |= BTN_LEFT;
    if (k[SDL_SCANCODE_RIGHT]) b |= BTN_RIGHT;
    if (k[SDL_SCANCODE_UP]) b |= BTN_UP;
    if (k[SDL_SCANCODE_DOWN]) b |= BTN_DOWN;
    if (k[SDL_SCANCODE_TAB]) b |= BTN_L;
    if (k[SDL_SCANCODE_G]) b |= BTN_R;
    if (k[SDL_SCANCODE_T]) b |= BTN_TAUNT;
    if (k[SDL_SCANCODE_GRAVE]) b |= BTN_PU;
    if (k[SDL_SCANCODE_F1]) b |= BTN_HELP;
    if (k[SDL_SCANCODE_F] || k[SDL_SCANCODE_LCTRL] || (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT))) b |= BTN_FIRE;
    in->lx = (f32)(k[SDL_SCANCODE_D] - k[SDL_SCANCODE_A]);
    in->ly = (f32)(k[SDL_SCANCODE_W] - k[SDL_SCANCODE_S]);
    in->rx = (f32)(k[SDL_SCANCODE_L] - k[SDL_SCANCODE_J]);
    in->ry = (f32)(k[SDL_SCANCODE_I] - k[SDL_SCANCODE_K]);
    if (g_textmode) { /* typing: only the arrows, Enter and Esc are buttons (E, Q, Space, WASD ... are letters) */
        b &= BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN | BTN_START | BTN_BACK;
        in->lx = in->ly = in->rx = in->ry = 0;
    }
    u32 kb = b;
    f32 pad_gas = 0, pad_rev = 0;
    int pad_type = CTRL_PAD;
    int pad_push = 0;
    int kb_axes = in->lx != 0 || in->ly != 0 || in->rx != 0 || in->ry != 0;
    if (g_pad && !SDL_GameControllerGetAttached(g_pad)) { /* a stale handle (pad reconnected, event missed): open it again */
        LOG("controller lost its connection: reopening");
        SDL_GameControllerClose(g_pad);
        g_pad = NULL;
        for (int i = 0; i < SDL_NumJoysticks(); i++)
            if (SDL_IsGameController(i) && (g_pad = SDL_GameControllerOpen(i))) break;
    }
    if (g_pad) {
        SDL_GameController *p = g_pad;
        /* which pad: a GameCube controller (USB adapter) gets the GameCube layout, everything else the Xbox one */
        static int gc = -1;
        if (gc < 0) {
            const char *nm = SDL_GameControllerName(p);
            gc = nm && (strstr(nm, "GameCube") || strstr(nm, "Gamecube") || strstr(nm, "GAMECUBE") || strstr(nm, "GC ")) ? 1 : 0;
        }
#define PADB(x) SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_##x)
        f32 rt = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.0f;
        f32 lt = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.0f;
        pad_gas = rt > 0.08f ? MIN(1.0f, rt) : 0.0f;
        pad_rev = lt > 0.08f ? MIN(1.0f, lt) : 0.0f;
        if (!gc) {
            /* Xbox 360: A hop, B back/close (in the car: handbrake), Y use (get in/out, buy), X taunt, RT fire (car: gas),
             * LT run (car: brake / reverse), RB grab/throw (car: next tune), d-pad left/right weapon, up/down power-up
             * (and menus), Start pause (never start again), Back / Select help - as on the TV (platform_android.c) */
            if (PADB(A)) b |= BTN_A;
            if (PADB(B)) b |= BTN_Y;
            if (PADB(Y)) b |= BTN_X;
            if (PADB(X)) b |= BTN_TAUNT;
            if (PADB(START)) b |= BTN_BACK;
            if (PADB(BACK)) b |= BTN_HELP;
            if (PADB(RIGHTSHOULDER)) b |= BTN_R;
            if (PADB(LEFTSTICK)) b |= BTN_TAUNT;
            if (rt > 0.37f) b |= BTN_FIRE;
            if (lt > 0.37f) b |= BTN_B;
        } else {
            /* GameCube (as on the Wii): A hop, B run (car: handbrake, menus: close), Y use, X taunt (pause: quit),
             * R fire (car: gas), L grab (car: brake / reverse), Start pause */
            if (PADB(A)) b |= BTN_A;
            if (PADB(B)) b |= BTN_B; /* (by SDL's button names - an adapter may label them differently) */
            if (PADB(Y)) b |= BTN_X;
            if (PADB(X)) b |= BTN_Y | BTN_TAUNT;
            if (PADB(START)) b |= BTN_BACK;
            if (rt > 0.37f) b |= BTN_FIRE;
            if (lt > 0.37f) b |= BTN_R;
        }
        if (PADB(DPAD_LEFT)) b |= BTN_LEFT | BTN_WPN_PREV;
        if (PADB(DPAD_RIGHT)) b |= BTN_RIGHT | BTN_L;
        if (PADB(DPAD_UP)) b |= BTN_UP | BTN_PU;
        if (PADB(DPAD_DOWN)) b |= BTN_DOWN | BTN_PU_PREV;
#undef PADB
        pad_type = gc ? CTRL_GC : CTRL_PAD;
        f32 lx = axis(SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX));
        f32 ly = -axis(SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY));
        f32 rx = axis(SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTX));
        f32 ry = -axis(SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTY));
        for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++) pad_push |= SDL_GameControllerGetButton(p, (SDL_GameControllerButton)i);
        pad_push |= fabsf(lx) > 0.5f || fabsf(ly) > 0.5f || fabsf(rx) > 0.5f || fabsf(ry) > 0.5f || rt > 0.37f || lt > 0.37f;
        if (lx || ly) { in->lx = lx; in->ly = ly; }
        if (rx || ry) { in->rx = rx; in->ry = ry; }
    }
    /* whichever was used last names the buttons. The pad wins when both are: Steam can send keys along with the pad's own buttons
     * (a clear push only - a worn stick that never quite rests must not keep the keyboard's names away) */
    static double pad_at = -10.0;
    if ((b & ~kb) || pad_push) pad_at = plat_time();
    if (plat_time() - pad_at < 1.0) g_ctrl = pad_type;
    else if (kb || kb_axes) g_ctrl = CTRL_KEYBOARD;
    else if (b || in->lx != 0 || in->ly != 0 || in->rx != 0 || in->ry != 0 || pad_gas > 0 || pad_rev > 0) g_ctrl = pad_type;
    in->triggers = g_ctrl != CTRL_KEYBOARD && g_pad;
    in->gas = in->triggers ? pad_gas : 0.0f;
    in->rev = in->triggers ? pad_rev : 0.0f;
    if (g_test) {
        b = 0;
        in->lx = in->ly = in->rx = in->ry = 0;
        in->gas = in->rev = 0;
        in->triggers = 0;
    }
    in->pressed = b & ~g_prev;
    in->held = b;
    g_prev = b;
    in->any = (any_down || in->pressed) && !g_test;
}

int plat_ctrl(void) { return g_ctrl; }
void plat_rumble(f32 strength, f32 seconds) {
    if (!g_pad || g_test || strength <= 0) return;
    u16 s = (u16)(CLAMP(strength, 0.0f, 1.0f) * 65535.0f);
    SDL_GameControllerRumble(g_pad, s, (u16)(s * 0.7f), (u32)(seconds * 1000.0f)); /* stops by itself */
}
void plat_swap(void) {
    show_pc_end();
    gfx_present();
    SDL_GL_SwapWindow(g_win);
    gfx_swapped();
}
double plat_time(void) { return SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
void plat_size(int *w, int *h) { SDL_GL_GetDrawableSize(g_win, w, h); }
void plat_set_title(const char *t) { SDL_SetWindowTitle(g_win, t); }
const char *plat_data_root(void) { /* BRW_DATA, else found by the exe: <exe>/data (a release) or <exe>/../gamedata/out/pc (the repo) */
    static char root[512];
    const char *e = getenv("BRW_DATA");
    if (e) return e;
    if (!root[0]) {
        char *bp = SDL_GetBasePath();
        const char *b = bp ? bp : "";
        static const char *k_try[] = {"data", "../gamedata/out/pc", "gamedata/out/pc"};
        snprintf(root, sizeof root, "data");
        for (int i = 0; i < 3; i++) {
            char p[1100];
            snprintf(p, sizeof p, "%s%s/pack.bin", b, k_try[i]);
            FILE *f = fopen(p, "rb");
            if (f) {
                fclose(f);
                snprintf(root, sizeof root, "%s%s", b, k_try[i]);
                break;
            }
        }
        if (bp) SDL_free(bp);
    }
    return root;
}
void *plat_big_alloc(size_t size) { return malloc(size); }
size_t plat_big_avail(void) { return (size_t)1 << 30; }
const char *plat_mem_note(void) { return ""; }
void *plat_small_alloc(size_t size) { return malloc(size); }
const char *plat_getenv(const char *name) { return getenv(name); }
void plat_shutdown(void) {
    if (g_pad) SDL_GameControllerClose(g_pad);
    SDL_GL_DeleteContext(g_gl);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
}

/* background jobs: on a PC the disk is fast - the job runs at once */
int plat_bg_run(void (*fn)(void *), void *arg) {
    fn(arg);
    return 1;
}
int plat_bg_busy(void) { return 0; }
void plat_bg_wait(void) {}
