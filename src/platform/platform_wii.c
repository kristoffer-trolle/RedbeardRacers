/* Wii platform: video + GX setup, Wiimote(+Nunchuk)/GameCube pad, SD card, MEM2. */
#include <fat.h>
#include <malloc.h>
#include <math.h>
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iosupport.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "platform.h"
#include "../audio/audio.h"
#include "../core/arena.h"
#include "loadshow.h"

#define FIFO_SIZE (256 * 1024)

static GXRModeObj *g_mode;
static int g_ctrl = -1;
static void *g_xfb[2];
static int g_fb;
static volatile int g_shown_fb; /* (the frame buffer on the TV while loading: the slideshow flips between the two) */
static u32 g_prev;
static double g_rumble_end; /* when the rumble stops (plat_time) */
static int g_rumbling;      /* 1 Wii Remote, 2 GameCube pad */
static volatile int g_reset;

static void on_reset(u32 irq, void *ctx) { g_reset = 1; }

/* Debug log on a real Wii (no Dolphin log there): every LOG line goes to sd:/apps/brw/log.txt (synced line by line,
 * so it survives a crash or a hang) - since 16-12 only with BRW_LOG=1 in env.txt (or a test), and no text on the TV over
 * the loading slideshow. Without BRW_LOG the file (a test's) stops after BOOT_FRAMES frames; with it it keeps
 * going, with a heartbeat every HEART_FRAMES. The load time always goes to loadtime.txt (loadshow.h). */
#define LOG_PATH "sd:/apps/brw/log.txt"
#define BOOT_FRAMES 600
static int g_roll_on; /* 16-12: the small rolling log (base.h) instead of the test log */
#define HEART_FRAMES 600
static const devoptab_t *g_con; /* the libogc text console's writer (stdout itself goes to Dolphin's log) */
static int g_con_on, g_log_verbose;
static u32 g_frames;

/* The loading screen (round 45): <data>/loading.img (tools/dev/loading_img.py: the name, Redbeard, "INDLÆSER") drawn at 2x
 * straight into the shown frame buffer, three dots after the word that blink (a timer alarm) (so a long load never looks
 * frozen), and under it only the latest log line (the console is cut down to that strip). No picture = the text header. */
static int g_img_x, g_img_y, g_dot_x, g_dot_y, g_dot_s, g_dot_g; /* (in frame buffer pixels) */
static volatile int g_dots_run;
static syswd_t g_dots_al;
static char g_last[80];
static int g_log_y; /* (frame buffer row of the latest log line) */

static u32 yuv2(int r, int g, int b) { /* two equal pixels as one YUYV word */
    int y = 16 + ((66 * r + 129 * g + 25 * b + 128) >> 8);
    int u = 128 + ((-38 * r - 74 * g + 112 * b + 128) >> 8);
    int v = 128 + ((112 * r - 94 * g - 18 * b + 128) >> 8);
    return (u32)y << 24 | (u32)u << 16 | (u32)y << 8 | (u32)v;
}
static void fb_rect(int x, int y, int w, int h, u32 c) { /* (x, w even) */
    u32 *fb = (u32 *)g_xfb[g_shown_fb];
    int pitch = g_mode->fbWidth / 2;
    for (int j = y; j < y + h && j < g_mode->xfbHeight; j++)
        for (int i = x / 2; i < (x + w) / 2 && i < pitch; i++) fb[j * pitch + i] = c;
}
/* (a periodic alarm: runs in the timer interrupt, nothing to schedule) */
static void dots_tick(syswd_t al, void *arg) {
    (void)al; (void)arg;
    static int ph;
    u32 on = yuv2(235, 235, 235), off = yuv2(0, 0, 0);
    for (int k = 0; k < 3; k++) fb_rect(g_dot_x + k * g_dot_g, g_dot_y, g_dot_s, g_dot_s, k <= ph ? on : off);
    ph = (ph + 1) % 3;
}
static void dots_stop(void) {
    if (!g_dots_run) return;
    g_dots_run = 0;
    SYS_RemoveAlarm(g_dots_al);
}
char g_plat_lang[4];
static int loading_picture(void) {
    char path[160];
    snprintf(path, sizeof path, "%s/loading_%s.img", plat_data_root(), g_plat_lang);
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(path, sizeof path, "%s/loading.img", plat_data_root());
        f = fopen(path, "rb");
    }
    if (!f) return 0;
    u16 hd[8];
    int ok = fread(hd, 2, 8, f) == 8 && !memcmp(hd, "BRL1", 4);
    int w = ok ? __builtin_bswap16(hd[2]) : 0, h = ok ? __builtin_bswap16(hd[3]) : 0; /* (the file is little endian) */
    u8 *row = ok && w > 0 && w <= 320 && h > 0 ? malloc(w * 3) : NULL;
    if (!row) { fclose(f); return 0; }
    int fw = g_mode->fbWidth, fh = g_mode->xfbHeight;
    g_img_x = (fw - w * 2) / 2 & ~1;
    g_img_y = MAX(0, (fh - h * 2 - 40) / 2);
    u32 *fb = (u32 *)g_xfb[0];
    for (int y = 0; y < h && g_img_y + y * 2 + 1 < fh; y++) { /* (one row at a time: no big buffer in MEM1) */
        if (fread(row, 3, w, f) != (size_t)w) break;
        u32 *d = fb + (g_img_y + y * 2) * (fw / 2) + g_img_x / 2;
        for (int x = 0; x < w; x++) d[x] = d[x + fw / 2] = yuv2(row[x * 3], row[x * 3 + 1], row[x * 3 + 2]);
    }
    free(row);
    fclose(f);
    g_dot_x = g_img_x + __builtin_bswap16(hd[4]) * 2, g_dot_y = g_img_y + __builtin_bswap16(hd[5]) * 2;
    g_dot_s = __builtin_bswap16(hd[6]) * 2, g_dot_g = __builtin_bswap16(hd[7]) * 2;
    g_log_y = MIN(fh - 20, g_img_y + h * 2 + 8); /* (the latest log line under the picture) */
    if (SYS_CreateAlarm(&g_dots_al) == 0) {
        struct timespec ts = {0, 400000000};
        SYS_SetPeriodicAlarm(g_dots_al, &ts, &ts, dots_tick, NULL);
        g_dots_run = 1;
    }
    return 1;
}

/* The loading slideshow (loadshow.h): a thread above the loading (it sleeps on the vsync between its frames) draws the
 * picture straight into the frame buffer that is not on the TV, zoomed (bilinear Y, nearest U/V) and faded, then shows
 * it. The first picture is read before anything else ("nothing on the screen" must be as short as possible);
 * the next one streams in, SHOW_CHUNK bytes a frame, into the second buffer while the current one is on (2 x 743 KB of
 * MEM1, freed at the first frame). */
#define SHOW_CHUNK (64 * 1024)
static int g_load_started; /* 21-12: plat_loading_start has run (the language menu's frames come before it) */
static double g_t0;          /* (plat_init: the load time is measured from here) */
static int g_show_n;         /* (pictures on the SD card) */
static double g_show_per;    /* (seconds per picture) */
static volatile int g_show_run;
static lwp_t g_show_th;
static u8 *g_show_buf[2];    /* (Y plane + U/V plane) */
static int g_show_w, g_show_h;
static int g_show_has[2] = {-1, -1}; /* (which picture each buffer holds, -1 none / still streaming) */
static int g_show_slot;      /* (the buffer on the screen) */
static FILE *g_show_f;       /* (the picture streaming in, into the other buffer) */
static int g_show_fk;
static size_t g_show_got;
static u8 *g_show_px;        /* (= g_show_buf[g_show_slot], for show_draw) */
static u32 g_show_frames;
static double g_show_ms;     /* (drawing time, for the log: what the show costs the loading) */
static double g_show_first, g_show_last;
static FILE *show_open(int k) { /* -> positioned at the pixels, or NULL */
    char path[160];
    snprintf(path, sizeof path, "%s/load/wii_%d.brl", plat_data_root(), k);
    FILE *f = arena_fopen(path, NULL, NULL);
    if (!f) return NULL;
    u8 hd[16];
    int ok = fread(hd, 1, 16, f) == 16 && !memcmp(hd, "BRL2", 4) && hd[8] == 1;
    int w = ok ? hd[4] << 8 | hd[5] : 0, h = ok ? hd[6] << 8 | hd[7] : 0;
    if (!ok || w < 64 || h < 64 || w > 1024 || h > 1024 || (g_show_w && (w != g_show_w || h != g_show_h))) {
        fclose(f);
        return NULL; /* (all the pictures are the same size: one pair of buffers) */
    }
    g_show_w = w, g_show_h = h;
    return f;
}
static int show_alloc(void) {
    for (int b = 0; b < 2; b++)
        if (!g_show_buf[b] && !(g_show_buf[b] = malloc((size_t)g_show_w * g_show_h * 2))) return 0;
    return 1;
}
/* one step of streaming the next picture into the buffer not on screen; whole = all of it now */
static void show_stream(int whole) {
    if (!g_show_f) return;
    size_t size = (size_t)g_show_w * g_show_h * 2, n = whole ? size - g_show_got : MIN(SHOW_CHUNK, size - g_show_got);
    size_t r = fread(g_show_buf[g_show_slot ^ 1] + g_show_got, 1, n, g_show_f);
    g_show_got += r;
    if (r != n || g_show_got >= size) {
        fclose(g_show_f);
        g_show_f = NULL;
        g_show_has[g_show_slot ^ 1] = g_show_got >= size ? g_show_fk : -1;
    }
}
static void show_next(int k) { /* start streaming picture k into the other buffer */
    if (g_show_f || g_show_n < 2 || g_show_has[g_show_slot ^ 1] == k) return;
    g_show_has[g_show_slot ^ 1] = -1;
    if ((g_show_f = show_open(k))) g_show_fk = k, g_show_got = 0;
}
/* (cheap on purpose - it runs beside the loading: each source row pair blended once per screen row, then sampled along the
 * row; every second screen row a copy of the one above (a TV's 480i shows little difference); written through the CPU
 * cache and flushed once, not straight into the uncached frame buffer; the fade only at the ends of a picture) */
static void show_draw(u32 *fb_k1, float zoom, float bright) {
    static u16 ix[1024];
    static u8 fx[1024];
    static u8 row[1024];
    int dw = g_mode->fbWidth, dh = g_mode->xfbHeight, w = g_show_w, h = g_show_h, pitch = dw / 2;
    u32 *fb = (u32 *)MEM_K1_TO_K0(fb_k1);
    long x0, y0, st;
    ls_window(w, h, dw, dh, zoom, &x0, &y0, &st);
    int lo = w, hi = 0;
    for (int i = 0; i < dw && i < 1024; i++) {
        long sx = x0 + i * st;
        int k = (int)(sx >> 16);
        if (k > w - 2) k = w - 2;
        ix[i] = (u16)k, fx[i] = (u8)(sx >> 8);
        lo = k < lo ? k : lo, hi = k + 1 > hi ? k + 1 : hi;
    }
    int b = (int)(bright * 256);
    const u8 *Y = g_show_px, *UV = g_show_px + (size_t)w * h;
    for (int j = 0; j < dh; j += 2) {
        long sy = y0 + j * st + st / 2; /* (the middle of the row pair) */
        int iy = (int)(sy >> 16), fy = (int)(sy >> 8) & 255;
        if (iy > h - 2) iy = h - 2;
        const u8 *r0 = Y + iy * w, *r1 = r0 + w, *uv = UV + (fy < 128 ? iy : iy + 1) * w;
        for (int k = lo; k <= hi; k++) row[k] = (u8)(r0[k] + (((r1[k] - r0[k]) * fy) >> 8));
        u32 *d = fb + j * pitch;
        if (b >= 256) {
            for (int i = 0; i < dw; i += 2) {
                int k0 = ix[i], k1 = ix[i + 1], c = k0 & ~1;
                u32 y0v = row[k0] + (((row[k0 + 1] - row[k0]) * fx[i]) >> 8);
                u32 y1v = row[k1] + (((row[k1 + 1] - row[k1]) * fx[i + 1]) >> 8);
                d[i >> 1] = y0v << 24 | (u32)uv[c] << 16 | y1v << 8 | uv[c + 1];
            }
        } else {
            for (int i = 0; i < dw; i += 2) {
                int k0 = ix[i], k1 = ix[i + 1], c = k0 & ~1;
                int y0v = row[k0] + (((row[k0 + 1] - row[k0]) * fx[i]) >> 8);
                int y1v = row[k1] + (((row[k1 + 1] - row[k1]) * fx[i + 1]) >> 8);
                y0v = 16 + ((y0v - 16) * b >> 8), y1v = 16 + ((y1v - 16) * b >> 8);
                int U = 128 + ((uv[c] - 128) * b >> 8), V = 128 + ((uv[c + 1] - 128) * b >> 8);
                d[i >> 1] = (u32)y0v << 24 | (u32)U << 16 | (u32)y1v << 8 | (u32)V;
            }
        }
        if (j + 1 < dh) memcpy(d + pitch, d, pitch * 4);
    }
    DCFlushRange(fb, pitch * 4 * dh);
}
static void *show_main(void *arg) {
    (void)arg;
    double t0 = plat_time();
    while (g_show_run) {
        int k;
        float zoom, bright;
        ls_at(plat_time() - t0, g_show_per, g_show_n, &k, &zoom, &bright);
        bright *= ls_out(plat_time());
        if (k != g_show_has[g_show_slot]) { /* (the next picture's turn: normally already streamed in) */
            if (g_show_f && g_show_fk == k) show_stream(1);
            if (g_show_has[g_show_slot ^ 1] == k) g_show_slot ^= 1;
        }
        g_show_px = g_show_buf[g_show_slot];
        if (g_show_has[g_show_slot] >= 0) {
            int back = g_shown_fb ^ 1;
            double a = plat_time();
            show_draw((u32 *)g_xfb[back], zoom, bright);
            g_show_ms += (plat_time() - a) * 1000.0;
            g_show_frames++;
            VIDEO_SetNextFramebuffer(g_xfb[back]);
            VIDEO_Flush();
            g_shown_fb = back;
        }
        show_next((g_show_has[g_show_slot] >= 0 ? g_show_has[g_show_slot] : k) + 1 < g_show_n ? (g_show_has[g_show_slot] >= 0 ? g_show_has[g_show_slot] : k) + 1 : 0);
        show_stream(0);
        for (int v = 0; v < 4; v++) VIDEO_WaitVSync(); /* (15 frames a second - 8.6 ms each: ~13 % of the CPU, the rest is
                                                         * the loading's; 30 a second made the load 35 % slower in Dolphin) */
    }
    return NULL;
}
static void show_stop(void) {
    if (!g_show_run) return;
    g_show_run = 0;
    LWP_JoinThread(g_show_th, NULL);
    LOG("slideshow: %d pictures, %.2f s each (last load %.2f s), the first one up %.2f s after the start; %u frames, %.1f ms a frame",
        g_show_n, g_show_per, g_show_last, g_show_first, (unsigned)g_show_frames, g_show_frames ? g_show_ms / g_show_frames : 0.0);
    if (g_show_f) fclose(g_show_f);
    g_show_f = NULL;
    for (int b = 0; b < 2; b++) free(g_show_buf[b]), g_show_buf[b] = NULL;
    g_fb = g_shown_fb; /* (plat_swap flips first: the game's first copy goes to the buffer not on the TV) */
}
static int show_start(void) {
    char path[160];
    for (g_show_n = 0; g_show_n < LS_MAX; g_show_n++) {
        snprintf(path, sizeof path, "%s/load/wii_%d.brl", plat_data_root(), g_show_n);
        if (!arena_file_there(path)) break;
    }
    /* the first picture right away, before the game reads anything (and its first frame drawn here too) */
    if (!g_show_n || !(g_show_f = show_open(0)) || !show_alloc()) {
        if (g_show_f) fclose(g_show_f);
        g_show_f = NULL;
        return 0;
    }
    g_show_fk = 0, g_show_got = 0, g_show_slot = 1; /* (streams into slot 0) */
    show_stream(1);
    g_show_slot = 0;
    if (g_show_has[0] != 0) return 0;
    double last = ls_last_time("sd:/apps/brw/loadtime.txt", 8.0);
    g_show_per = last / g_show_n < LS_MIN_PER ? LS_MIN_PER : last / g_show_n;
    g_show_first = plat_time() - g_t0, g_show_last = last; /* (logged at the end: the log file is not open yet) */
    g_show_run = 1;
    static u8 stack[16 * 1024] ATTRIBUTE_ALIGN(32);
    if (LWP_CreateThread(&g_show_th, show_main, NULL, stack, sizeof stack, 80) != 0) {
        g_show_run = 0;
        return 0;
    }
    return 1;
}

/* text straight into the frame buffer with libogc's console font (no console on the loading screen: it scrolls the
 * whole frame buffer, picture and all, and a second CON_Init hung the Wii) */
extern u8 console_font_8x16[];
static void fb_text(int x, int y, const char *t, int r, int g, int b) {
    u32 bg = yuv2(0, 0, 0), fg = yuv2(r, g, b);
    int fy = fg >> 24, fu = fg >> 16 & 255, fv = fg & 255;
    fb_rect(x, y, g_mode->fbWidth - x * 2, 16, bg);
    u32 *fb = (u32 *)g_xfb[g_shown_fb];
    int pitch = g_mode->fbWidth / 2;
    for (; *t && x + 8 <= g_mode->fbWidth - 16; t++, x += 8) {
        const u8 *gl = console_font_8x16 + (u8)*t * 16;
        for (int j = 0; j < 16 && y + j < g_mode->xfbHeight; j++)
            for (int i = 0; i < 8; i += 2) { /* (a YUYV word = two pixels: each its own Y, the colour shared) */
                int a1 = gl[j] >> (7 - i) & 1, a2 = gl[j] >> (6 - i) & 1;
                if (!a1 && !a2) continue;
                fb[(y + j) * pitch + (x + i) / 2] = (u32)(a1 ? fy : 16) << 24 | (u32)(a1 || a2 ? fu : 128) << 16 |
                                                    (u32)(a2 ? fy : 16) << 8 | (u32)(a1 || a2 ? fv : 128);
            }
    }
}

void plat_log_line(const char *line) {
    if (!g_con_on || !g_con) return;
    if (line != g_last) snprintf(g_last, sizeof g_last, "%.72s", line);
    if (g_con_on == 2) { /* (no picture: the console, the lines one after the other) */
        g_con->write_r(_REENT, NULL, line, strlen(line));
        g_con->write_r(_REENT, NULL, "\n", 1);
        return;
    }
    /* (16-12: no log text over the loading pictures - the log is in log.txt with BRW_LOG=1) */
}

/* the game stopped before its first frame (out of memory, missing data ...): keep the text on the TV so it can be read */
static int g_quit; /* a wanted stop (plat_shutdown): nothing to read */
static void hold_screen(void) {
    if (g_quit) return;
    if (!g_con_on || !g_con) return;
    dots_stop();
    show_stop();
    if (g_show_n) g_log_y = g_mode->xfbHeight - 40; /* (the slideshow has no strip under a picture: near the bottom) */
    if (g_con_on == 2) {
        static const char *t = "\n\x1b[31;1m  GAME STOPPED - BRW_LOG=1 in apps/brw/env.txt gives a log\x1b[37;0m\n";
        g_con->write_r(_REENT, NULL, t, strlen(t));
    } else {
        fb_text(24, g_log_y - 18, "GAME STOPPED - BRW_LOG=1 in apps/brw/env.txt gives a log", 255, 60, 60);
    }
    sleep(30);
}

static u32 mem1_free_kb(void) {
    struct mallinfo mi = mallinfo();
    u32 arena = (u32)((u8 *)SYS_GetArena1Hi() - (u8 *)SYS_GetArena1Lo());
    return (arena + (u32)mi.fordblks) >> 10;
}

int plat_init(const char *title, int w, int h) {
    g_t0 = plat_time();
    LWP_SetThreadPriority(LWP_GetSelf(), 64); /* (explicit: the background job thread runs below it, plat_bg_run) */
    VIDEO_Init();
    WPAD_Init();
    WPAD_SetDataFormat(WPAD_CHAN_0, WPAD_FMT_BTNS_ACC_IR);
    PAD_Init();
    SYS_SetResetCallback(on_reset);
    g_mode = VIDEO_GetPreferredMode(NULL);
    for (int i = 0; i < 2; i++) {
        g_xfb[i] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(g_mode));
        VIDEO_ClearFrameBuffer(g_mode, g_xfb[i], COLOR_BLACK); /* (uncleared = green noise on a real Wii) */
    }
    /* text console on the shown frame buffer for the loading log; stdout then goes back to Dolphin's log */
    CON_Init(g_xfb[0], 24, 24, g_mode->fbWidth - 48, g_mode->xfbHeight - 48, g_mode->fbWidth * VI_DISPLAY_PIX_SZ);
    g_con = devoptab_list[STD_OUT];
    g_con_on = 1;
    SYS_STDIO_Report(true); /* printf -> Dolphin log / USB Gecko */
    VIDEO_Configure(g_mode);
    VIDEO_SetNextFramebuffer(g_xfb[0]);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (g_mode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
    atexit(hold_screen);

    void *fifo = memalign(32, FIFO_SIZE);
    memset(fifo, 0, FIFO_SIZE);
    GX_Init(fifo, FIFO_SIZE);
    f32 yscale = GX_GetYScaleFactor(g_mode->efbHeight, g_mode->xfbHeight);
    u32 xfb_h = GX_SetDispCopyYScale(yscale);
    GX_SetDispCopySrc(0, 0, g_mode->fbWidth, g_mode->efbHeight);
    GX_SetDispCopyDst(g_mode->fbWidth, xfb_h);
    GX_SetCopyFilter(g_mode->aa, g_mode->sample_pattern, GX_TRUE, g_mode->vfilter);
    GX_SetFieldMode(g_mode->field_rendering, ((g_mode->viHeight == 2 * g_mode->xfbHeight) ? GX_ENABLE : GX_DISABLE));
    GX_SetPixelFmt(g_mode->aa ? GX_PF_RGB565_Z16 : GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetDispCopyGamma(GX_GM_1_0);
    if (!fatInitDefault()) {
        plat_log_line("SD-KORTET KAN IKKE LAESES");
        sleep(8);
        return 0;
    }
    extern FILE *g_log_file;
    const char *v = plat_getenv("BRW_LOG");
    g_log_verbose = v && *v && *v != '0';
    /* (16-12: the log file only when asked for - BRW_LOG=1 in env.txt, or a test; loadtime.txt always) */
    if ((g_log_verbose || plat_getenv("BRW_SHOT") || plat_getenv("BRW_LOADSHOT")) && !plat_getenv("BRW_LOGROLL")) g_log_file = fopen(LOG_PATH, "w");
    else log_rolling(LOG_PATH, "sd:/apps/brw/log_old.txt"), g_roll_on = 1; /* (16-12: always a small log - at most 2 x 50 KB) */
    LOG("build %s %s, IOS %d v%d, video %ux%u (xfb %u, mode %u)%s", __DATE__, __TIME__, IOS_GetVersion(),
        IOS_GetRevision(), g_mode->fbWidth, g_mode->efbHeight, g_mode->xfbHeight, (unsigned)g_mode->viTVMode,
        g_log_verbose ? ", BRW_LOG=1" : "");
    LOG("MEM1 arena %p-%p, free %u KB; MEM2 arena %p-%p", SYS_GetArena1Lo(), SYS_GetArena1Hi(), mem1_free_kb(),
        SYS_GetArena2Lo(), SYS_GetArena2Hi());
    return 1;
}

/* 21-12: the loading screen starts here - after the language menu (lang_choose), so the menu comes up at once; the load time
 * is measured from here */
void plat_loading_start(void) {
    g_t0 = plat_time();
    g_load_started = 1;
    if (!show_start() && !loading_picture()) { /* (no pictures in the data: the text header) */
        static const char *hdr = "\n\x1b[33;1m  REDBEARD RACERS\x1b[37;0m\n\n\x1b[36;1m  LOADING ...\x1b[37;0m\n\n";
        g_con->write_r(_REENT, NULL, hdr, strlen(hdr));
        g_con_on = 2; /* (plain lines) */
    }
}

#define STICK_DZ 0.22f /* (round 48: a worn / drifting stick turned the camera non-stop: a bigger dead zone, rescaled so a
                          * full push is still 1 - as the 3DS) */
static f32 stick(s8 v) {
    f32 f = v / 80.0f;
    if (f > -STICK_DZ && f < STICK_DZ) return 0.0f;
    f = (f > 0 ? f - STICK_DZ : f + STICK_DZ) / (1.0f - STICK_DZ);
    return CLAMP(f, -1.0f, 1.0f);
}

void plat_poll(Input *in) {
    WPAD_ScanPads();
    PAD_ScanPads();
    u32 w = WPAD_ButtonsHeld(0), b = 0;
    u16 gc = PAD_ButtonsHeld(0);
    WPADData *wd = WPAD_Data(0);
    int nunchuk = wd && wd->exp.type == WPAD_EXP_NUNCHUK;
    in->lx = in->ly = in->rx = in->ry = 0;
    /* GameCube controller, laid out like the GameCube's own action / LEGO games: stick = move, C-stick = camera,
     * A jump, B run / handbrake (and closes menus), Y get in/out / use / buy, X taunt (pause: quit), R fire
     * (car: gas), L grab (car: brake / reverse), Start pause (restart from the pause screen), Z unused,
     * d-pad left/right = weapon, up/down = power-up (and menus) */
    if (gc & PAD_BUTTON_A) b |= BTN_A;
    if (gc & PAD_BUTTON_B) b |= BTN_B;
    if (gc & PAD_BUTTON_Y) b |= BTN_X;
    if (gc & PAD_BUTTON_X) b |= BTN_Y | BTN_TAUNT;
    if (gc & PAD_TRIGGER_R) b |= BTN_FIRE;
    if (gc & PAD_TRIGGER_L) b |= BTN_R;
    if (gc & PAD_BUTTON_START) b |= BTN_BACK; /* pause */
    if (gc & PAD_BUTTON_RIGHT) b |= BTN_L | BTN_RIGHT;
    if (gc & PAD_BUTTON_LEFT) b |= BTN_WPN_PREV | BTN_LEFT;
    if (gc & PAD_BUTTON_UP) b |= BTN_PU | BTN_UP;
    if (gc & PAD_BUTTON_DOWN) b |= BTN_PU_PREV | BTN_DOWN;
    in->lx = stick(PAD_StickX(0));
    in->ly = stick(PAD_StickY(0));
    in->rx = stick(PAD_SubStickX(0));
    in->ry = stick(PAD_SubStickY(0));
    /* which controller is in use (the button names on the screen follow it) */
    if (gc || in->lx != 0 || in->ly != 0 || in->rx != 0 || in->ry != 0) g_ctrl = CTRL_GC;
    else if (nunchuk && (w || wd->exp.nunchuk.js.mag > 0.3f)) g_ctrl = CTRL_NUNCHUK;
    else if (wd && wd->exp.type == WPAD_EXP_NONE && (w & ~WPAD_BUTTON_HOME)) g_ctrl = CTRL_REMOTE;
    else if (g_ctrl < 0) g_ctrl = nunchuk ? CTRL_NUNCHUK : (wd && wd->err == WPAD_ERR_NONE) ? CTRL_REMOTE : CTRL_GC;
    if (nunchuk) {
        /* Wii Remote + Nunchuk: stick = move, Remote d-pad = camera, A jump, B (trigger) fire, Z run / handbrake,
         * C get in/out, 1 taunt, 2 next tune, + next weapon, - next power-up, Home quit */
        joystick_t *js = &wd->exp.nunchuk.js;
        f32 mag = js->mag, ang = js->ang * 3.14159265f / 180.0f;
        if (mag > STICK_DZ) {
            mag = MIN(1.0f, (mag - STICK_DZ) / (1.0f - STICK_DZ));
            in->lx = mag * sinf(ang);
            in->ly = mag * cosf(ang);
        }
        if (w & WPAD_BUTTON_A) b |= BTN_A;
        if (w & WPAD_BUTTON_B) b |= BTN_FIRE;
        if (w & WPAD_NUNCHUK_BUTTON_Z) b |= BTN_B;
        if (w & WPAD_NUNCHUK_BUTTON_C) b |= BTN_X;
        if (w & WPAD_BUTTON_1) b |= BTN_TAUNT | BTN_Y;
        if (w & WPAD_BUTTON_2) b |= BTN_R;
        if (w & WPAD_BUTTON_PLUS) b |= BTN_L;
        if (w & WPAD_BUTTON_MINUS) b |= BTN_PU;
        if (w & WPAD_BUTTON_LEFT) in->rx = -1;
        if (w & WPAD_BUTTON_RIGHT) in->rx = 1;
        if (w & WPAD_BUTTON_UP) in->ry = 1;
        if (w & WPAD_BUTTON_DOWN) in->ry = -1;
    } else if (wd && wd->exp.type == WPAD_EXP_NONE && (w & ~WPAD_BUTTON_HOME)) {
        /* Wii Remote alone, held sideways like an NES pad (d-pad on the left): d-pad = move / drive,
         * 2 jump, 1 fire, A get in/out, B run / handbrake, + next weapon, - next power-up. No camera control. */
        if (w & WPAD_BUTTON_RIGHT) in->ly = 1;  /* sideways: the d-pad's "right" points forward */
        if (w & WPAD_BUTTON_LEFT) in->ly = -1;
        if (w & WPAD_BUTTON_UP) in->lx = -1;
        if (w & WPAD_BUTTON_DOWN) in->lx = 1;
        if (w & WPAD_BUTTON_2) b |= BTN_A;
        if (w & WPAD_BUTTON_1) b |= BTN_FIRE;
        if (w & WPAD_BUTTON_A) b |= BTN_X;
        if (w & WPAD_BUTTON_B) b |= BTN_B;
        if (w & WPAD_BUTTON_PLUS) b |= BTN_L;
        if (w & WPAD_BUTTON_MINUS) b |= BTN_PU;
    }
    if (w & WPAD_BUTTON_HOME) b |= BTN_BACK;
    { /* the GameCube pad's analog L / R: brake-reverse / gas in the car */
        int r = PAD_TriggerR(0), l = PAD_TriggerL(0);
        in->triggers = plat_ctrl() == CTRL_GC;
        in->gas = in->triggers && r > 24 ? MIN(1.0f, (r - 24) / 180.0f) : 0.0f;
        in->rev = in->triggers && l > 24 ? MIN(1.0f, (l - 24) / 180.0f) : 0.0f;
    }
    in->pressed = b & ~g_prev;
    in->held = b;
    { static u32 raw_prev; u32 raw = (w & 0xFFFFu) | (u32)(w >> 16 & 0x3u) << 16 | (u32)(gc & 0x1F7Fu) << 18; /* (Remote + Nunchuk C/Z + GameCube buttons) */
      in->any = (raw & ~raw_prev) != 0; raw_prev = raw; }
    in->quit = g_reset;
    g_prev = b;
    if (g_rumbling && plat_time() > g_rumble_end) { /* stop the motor again */
        if (g_rumbling == 2) PAD_ControlMotor(PAD_CHAN0, PAD_MOTOR_STOP);
        else WPAD_Rumble(WPAD_CHAN_0, 0);
        g_rumbling = 0;
    }
}

int plat_cheat(void) { return 0; } /* (no keyboard) */
void plat_text_mode(int on) { (void)on; }
u32 plat_text_char(void) { return 0; }
int plat_ctrl(void) { return g_ctrl < 0 ? CTRL_GC : g_ctrl; }
void plat_rumble(f32 strength, f32 seconds) {
    if (strength < 0.15f) return; /* (on / off motors: only the stronger kicks) */
    int gc = plat_ctrl() == CTRL_GC;
    if (gc) PAD_ControlMotor(PAD_CHAN0, PAD_MOTOR_RUMBLE);
    else WPAD_Rumble(WPAD_CHAN_0, 1);
    g_rumbling = gc ? 2 : 1;
    g_rumble_end = plat_time() + seconds;
}

void plat_swap(void) {
    if (!g_load_started) goto swap; /* (the language menu: no "first frame" yet) */
    if (g_con_on) LOG("first frame (MEM1 free %u KB); files: %u read, %u KB in %.2f s", mem1_free_kb(), (unsigned)g_io_files, (unsigned)g_io_kb, g_io_time);
    if (g_con_on) {
        snd_stream_stop(1.0f); /* (the loading song fades out) */
        if (g_show_run && !plat_getenv("BRW_SHOT")) { /* 18-12: the picture fades to black first (the show thread draws it) */
            g_ls_out_t0 = plat_time();
            usleep((useconds_t)((LS_OUT + 0.1) * 1e6));
        }
        dots_stop();
        show_stop();
        double secs = plat_time() - g_t0;
        char extra[96];
        snprintf(extra, sizeof extra, "Wii: %u files, %u KB, SD %.2f s", (unsigned)g_io_files, (unsigned)g_io_kb, g_io_time);
        LOG("LOAD TIME %.2f s (start -> first frame; %s)", secs, extra);
        ls_save_time("sd:/apps/brw/loadtime.txt", secs, extra);
        if (plat_getenv("BRW_LOADSHOT")) { /* (test: what the loading screen looked like) */
            FILE *f = fopen("sd:/apps/brw/load.yuv", "wb");
            if (f) { fwrite(g_xfb[g_shown_fb], 2, g_mode->fbWidth * g_mode->xfbHeight, f); fclose(f); }
        }
    }
    g_con_on = 0; /* the game draws over the console's frame buffer from now on */
swap:
    g_frames++;
    extern FILE *g_log_file;
    if (g_log_file && !g_roll_on && g_frames % HEART_FRAMES == 0) LOG("alive: frame %u, MEM1 free %u KB", (unsigned)g_frames, mem1_free_kb());
    if (g_log_file && !g_log_verbose && !g_roll_on && g_frames == BOOT_FRAMES) {
        LOG("start ok - the log stops here (BRW_LOG=1 in env.txt keeps it going)");
        fclose(g_log_file);
        g_log_file = NULL;
    }
    { extern void r_wii_brighten(void); r_wii_brighten(); } /* (14-12: a little lighter on the TV) */
    GX_DrawDone();
    g_fb ^= 1;
    GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    GX_SetColorUpdate(GX_TRUE);
    GX_CopyDisp(g_xfb[g_fb], GX_TRUE);
    GX_Flush();
    VIDEO_SetNextFramebuffer(g_xfb[g_fb]);
    VIDEO_Flush();
    VIDEO_WaitVSync();
}

double plat_time(void) { return ticks_to_microsecs(gettime()) / 1e6; }
void plat_size(int *w, int *h) {
    *w = g_mode->fbWidth;
    *h = g_mode->efbHeight;
}
void plat_set_title(const char *t) { (void)t; }
const char *plat_data_root(void) { return "sd:/apps/brw/data"; }

/* Claims memory from MEM2 (64 MB); MEM1 (24 MB) stays for code, stack, heap. */
/* A real Wii (Homebrew Channel, IOS58) leaves MEM2 up to ~0x933E0000 to us - IOS owns the rest; Dolphin reports
 * more (0x935C6F60), so we never go past the real limit: what runs in Dolphin also fits on the console */
#define MEM2_SAFE_TOP ((u8 *)0x933E0000)
static u8 *mem2_hi(void) {
    u8 *hi = (u8 *)SYS_GetArena2Hi();
    return hi > MEM2_SAFE_TOP ? MEM2_SAFE_TOP : hi;
}
static char g_note[80];
const char *plat_mem_note(void) { return g_note; }
size_t plat_big_avail(void) {
    u8 *lo = (u8 *)ALIGN_UP((size_t)SYS_GetArena2Lo(), 32), *hi = mem2_hi();
    return hi > lo ? (size_t)(hi - lo) : 0;
}
void *plat_small_alloc(size_t size) {
    void *p = memalign(32, size);
    LOG("MEM1: want %u KB -> %s", (unsigned)(size >> 10), p ? "ok" : "NO ROOM");
    if (!p) snprintf(g_note, sizeof g_note, "MEM1 MANGLER %u KB", (unsigned)(size >> 10));
    return p;
}
void *plat_big_alloc(size_t size) {
    u8 *lo = (u8 *)ALIGN_UP((size_t)SYS_GetArena2Lo(), 32), *hi = mem2_hi();
    LOG("MEM2: lo %p hi %p, want %u KB -> %s", lo, hi, (unsigned)(size >> 10), lo + size > hi ? "NO ROOM" : "ok");
    if (lo + size > hi) {
        snprintf(g_note, sizeof g_note, "MEM2 MANGLER %u KB (FRI %u KB)", (unsigned)(size >> 10), (unsigned)((hi - lo) >> 10));
        return NULL;
    }
    SYS_SetArena2Lo(lo + size);
    return lo;
}

/* Test hooks without a command line: KEY=VALUE lines in sd:/apps/brw/env.txt */
const char *plat_getenv(const char *name) {
    static char buf[1024];
    static size_t n;
    static int loaded;
    if (!loaded) {
        loaded = 1;
        FILE *f = fopen("sd:/apps/brw/env.txt", "rb");
        if (f) {
            n = fread(buf, 1, sizeof buf - 1, f);
            fclose(f);
        }
        for (size_t i = 0; i < n; i++)
            if (buf[i] == '\r' || buf[i] == '\n') buf[i] = 0; /* lines -> C strings */
    }
    size_t len = strlen(name);
    for (size_t i = 0; i < n; i += strlen(buf + i) + 1)
        if (!strncmp(buf + i, name, len) && buf[i + len] == '=') return buf + i + len + 1;
    return NULL;
}

void plat_shutdown(void) {
    g_quit = 1;
    extern FILE *g_log_file;
    if (g_log_file) {
        LOG("shutdown");
        fclose(g_log_file);
        g_log_file = NULL;
    }
    if (g_reset) SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
    exit(0);
}

/* background jobs (plat_bg_run): one LWP thread per job, below the main thread's priority - it runs while the game
 * waits for the vertical blank / the GPU, and while it waits for the SD card the game runs */
static lwp_t g_bg = LWP_THREAD_NULL;
static void (*g_bg_fn)(void *);
static void *g_bg_arg;
static volatile int g_bg_busy;
static void *bg_main(void *a) {
    (void)a;
    g_bg_fn(g_bg_arg);
    g_bg_busy = 0;
    return NULL;
}
int plat_bg_busy(void) { return g_bg_busy; }
void plat_bg_wait(void) {
    if (g_bg != LWP_THREAD_NULL) LWP_JoinThread(g_bg, NULL);
    g_bg = LWP_THREAD_NULL;
}
int plat_bg_run(void (*fn)(void *), void *arg) {
    if (g_bg_busy) return 0;
    plat_bg_wait(); /* (the last one has finished: reclaim it) */
    g_bg_fn = fn, g_bg_arg = arg;
    g_bg_busy = 1;
    if (LWP_CreateThread(&g_bg, bg_main, NULL, NULL, 32 * 1024, 30) < 0) { /* (main runs at 64) */
        g_bg = LWP_THREAD_NULL;
        fn(arg);
        g_bg_busy = 0;
    }
    return 1;
}
