/* The loading slideshow (16-12-2026: like San Andreas' loading screens): the pictures <data>/load/<plat>_<n>.brl
 * (tools/dev/loadscreens.py) one after the other, each 1/n of the last measured load time, starting over if the loading takes
 * longer; each one zooms slowly in (LS_ZOOM) and fades in / out (LS_FADE). The load time (start -> first frame) is
 * appended to loadtime.txt on the SD card / next to the exe every start, and its last line sets the next start's pace.
 * Shared by platform_wii.c, platform_3ds.c and platform_sdl.c (static: each includes it once). */
#ifndef LOADSHOW_H
#define LOADSHOW_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LS_MAX 8
#define LS_ZOOM 0.06f  /* (zoom at the end of a picture: 1.06 - "very little") */
#define LS_FADE 0.25f  /* (seconds of fade from / to black at each end of a picture) */
#define LS_OUT 0.5 /* 18-12: at the end the show fades to black over this long (then the title screen fades in from black) */
static volatile double g_ls_out_t0; /* when that fade began (0: not yet) */
static float ls_out(double now) {
    if (g_ls_out_t0 <= 0) return 1.0f;
    double k = 1.0 - (now - g_ls_out_t0) / LS_OUT;
    return (float)(k < 0 ? 0 : k > 1 ? 1 : k);
}
#define LS_MIN_PER 1.5 /* (each picture at least this long, however fast the last load was) */

/* the last load time in loadtime.txt ("12.34 s ..." per line), or def */
static double ls_last_time(const char *path, double def) {
    FILE *f = fopen(path, "rb");
    if (!f) return def;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    double v = def;
    for (char *l = buf; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
        double x = atof(l);
        if (x > 0.05 && x < 600) v = x;
    }
    return v;
}
/* one line per start; the file is started over when it gets long (the last line is all the next start needs) */
static void ls_save_time(const char *path, double secs, const char *extra) {
    FILE *f = fopen(path, "rb");
    long len = 0;
    if (f) {
        fseek(f, 0, SEEK_END);
        len = ftell(f);
        fclose(f);
    }
    f = fopen(path, len > 3000 ? "wb" : "ab");
    if (!f) return;
    fprintf(f, "%.2f s  (built %s %s)  %s\n", secs, __DATE__, __TIME__, extra ? extra : "");
    fclose(f);
}
/* at t seconds into the show: which picture, how far zoomed in (1 .. 1 + LS_ZOOM) and how bright (0..1) */
static void ls_at(double t, double per, int n, int *idx, float *zoom, float *bright) {
    if (n < 1) n = 1;
    long k = (long)(t / per);
    double f = t - k * per;
    *idx = (int)(k % n);
    *zoom = 1.0f + LS_ZOOM * (float)(f / per);
    double b = f < LS_FADE ? f / LS_FADE : per - f < LS_FADE ? (per - f) / LS_FADE : 1.0;
    *bright = (float)(b < 0 ? 0 : b > 1 ? 1 : b);
}
/* the source window (in picture pixels, 16.16 fixed point) that fills a dw x dh screen ("cover", centred) at a zoom:
 * the top-left corner and the step per screen pixel */
static void ls_window(int sw, int sh, int dw, int dh, float zoom, long *x0, long *y0, long *step) {
    float s = (float)sw / dw < (float)sh / dh ? (float)sw / dw : (float)sh / dh; /* (picture pixels per screen pixel at 1x) */
    s /= zoom;
    *step = (long)(s * 65536.0f);
    *x0 = (long)((sw - dw * s) * 0.5f * 65536.0f);
    *y0 = (long)((sh - dh * s) * 0.5f * 65536.0f);
}
#endif
