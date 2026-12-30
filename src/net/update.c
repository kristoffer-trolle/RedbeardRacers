/* The game's own update (update.h). The list (update.txt, made and signed by tools/make_release.py):
 *
 *   BRWU 1
 *   version 1.4
 *   disc 1                      the pack.bin the version needs (core/version.h: BRW_DISC)
 *   from https://.../1.4/       where the files are
 *   file <platform> <where> <size> <sha256> <pack id or -> <name>
 *   ...
 *   sig <hex>                   ECDSA P-256 / SHA-256 over everything above
 *
 * <where>: "@" = the program itself, "data/x" = in the data folder, else beside the data folder. A pack whose id (its last 32 bytes) is
 * already right is not fetched again. Everything is fetched and checked first as <file>.new; only then the old files are
 * replaced, the program last - whatever breaks before that leaves the old game as it was. */
#include "update.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../audio/audio.h"
#include "../core/version.h"
#include "../platform/platform.h"
#include "../render/render.h"
#include "bearssl.h"
#include "https.h"
#include "update_key.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define LIST_URL "https://raw.githubusercontent.com/kristoffer-trolle/RedbeardRacers/main/update.txt"
#if defined(GEKKO)
#define PLAT "wii"
#define CHECK_SECS 9.0 /* (its Wi-Fi alone takes 2-5 s to wake up) */
#define PROGRAM "sd:/apps/brw/boot.dol"
#define KEY_SKIP "B"
#elif defined(__3DS__)
#define CHECK_SECS 10.0 /* (joining the Wi-Fi, a slow name look-up and the keys take a few; any button skips it) */
#define KEY_SKIP "B"
#ifdef BRW_N3DS
#define PLAT "n3ds"
#define PROGRAM "sdmc:/3ds/brw_new3ds.3dsx"
#else
#define PLAT "3ds"
#define PROGRAM "sdmc:/3ds/brw/brw.3dsx"
#endif
#elif defined(__ANDROID__)
#define PLAT "android"
#define CHECK_SECS 4.0
#define PROGRAM ""
#define KEY_SKIP "B / BACK"
#else
#define PLAT "pc"
#define CHECK_SECS 3.0
#define PROGRAM "brw.exe"
#define KEY_SKIP "ESC"
#endif
#define VER_NUM(a, b, c) (((a) * 1000 + (b)) * 100 + (c))
#define MY_VERSION VER_NUM(BRW_VER_MAJOR, BRW_VER_MINOR, BRW_VER_PATCH)

typedef struct { char dst[300]; char url[400]; u32 size; u8 sha[32]; } UpFile;
enum { U_CHECK, U_NONE, U_DISC, U_LOAD, U_PLACE, U_INSTALL, U_DONE, U_FAILED };
static struct {
    volatile int state, over, cancel; /* (over: the thread has ended) */
    int started, net;
    char prog[300], ver[16], err[128], list_url[300];
    UpFile f[6];
    int n;
    volatile u32 got, total;
    double give_up;
} U;

/* ---------------------------------------------------------------- the list */
typedef struct { char *b; u32 n, cap; } Text;
static int text_sink(void *ctx, const u8 *d, u32 n) {
    Text *t = ctx;
    if (t->n + n >= t->cap) return 0;
    memcpy(t->b + t->n, d, n);
    t->n += n, t->b[t->n] = 0;
    return 1;
}
static int unhex(const char *s, u8 *out, int max) {
    int n = 0;
    for (; n < max; n++, s += 2) {
        int v = 0;
        for (int k = 0; k < 2; k++) {
            char c = s[k];
            int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0) return n;
            v = v * 16 + d;
        }
        out[n] = (u8)v;
    }
    return n;
}
static int signed_ok(char *txt) { /* the signature over all before the last line "sig ..." (cut off then) */
    char *s = strstr(txt, "\nsig ");
    u8 sig[80], hash[32];
    if (!s) return 0;
    s++;
    int n = unhex(s + 4, sig, sizeof sig);
    br_sha256_context h;
    br_sha256_init(&h);
    br_sha256_update(&h, txt, (size_t)(s - txt));
    br_sha256_out(&h, hash);
    *s = 0;
    br_ec_public_key pk = {BR_EC_secp256r1, (unsigned char *)k_update_key, sizeof k_update_key};
    return br_ecdsa_vrfy_asn1_get_default()(br_ec_get_default(), hash, sizeof hash, &pk, sig, (size_t)n) == 1;
}
/* a pack's trailer: its disc version and id */
static int pack_id(const char *path, u32 *disc, u8 id[32]) {
    u8 t[40];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int ok = fseek(f, -40, SEEK_END) == 0 && fread(t, 1, 40, f) == 40 && !memcmp(t, "BRID", 4);
    fclose(f);
    if (!ok) return 0;
    *disc = (u32)t[4] | (u32)t[5] << 8 | (u32)t[6] << 16 | (u32)t[7] << 24;
    memcpy(id, t + 8, 32);
    return 1;
}
static void where(const char *dst, char *out, size_t n) {
    const char *root = plat_data_root();
    if (!strcmp(dst, "@")) { snprintf(out, n, "%s", U.prog); return; }
    if (!strncmp(dst, "data/", 5)) { snprintf(out, n, "%s/%s", root, dst + 5); return; }
    const char *e = strrchr(root, '/');
    snprintf(out, n, "%.*s/%s", (int)(e ? e - root : 0), root, dst);
}
static int read_list(char *txt) { /* -> the new state */
    int maj = 0, min = 0, patch = 0, disc = 0;
    char from[300] = "";
    if (strncmp(txt, "BRWU 1\n", 7) || !signed_ok(txt)) return snprintf(U.err, sizeof U.err, "the update list is not ours"), U_NONE;
    for (char *l = txt, *nl; l && *l; l = nl) {
        nl = strchr(l, '\n');
        if (nl) *nl++ = 0;
        char plat[16], dst[64], sha[65], id[65], name[80];
        unsigned size;
        if (!strncmp(l, "version ", 8)) sscanf(l + 8, "%d.%d.%d", &maj, &min, &patch);
        else if (!strncmp(l, "disc ", 5)) disc = atoi(l + 5);
        else if (!strncmp(l, "from ", 5)) snprintf(from, sizeof from, "%s", l + 5);
        else if (sscanf(l, "file %15s %63s %u %64s %64s %79s", plat, dst, &size, sha, id, name) == 6 && !strcmp(plat, PLAT) && U.n < ARRAY_LEN(U.f)) {
            UpFile *f = &U.f[U.n];
            u8 want[32], have[32];
            u32 d;
            where(dst, f->dst, sizeof f->dst);
            if (unhex(id, want, 32) == 32 && pack_id(f->dst, &d, have) && !memcmp(want, have, 32)) continue; /* (that pack is the same) */
            if (unhex(sha, f->sha, 32) != 32) continue;
            f->size = size;
            snprintf(f->url, sizeof f->url, "%s%s", from, name);
            U.n++, U.total += size;
        }
    }
    if (patch) snprintf(U.ver, sizeof U.ver, "%d.%d.%d", maj, min, patch);
    else snprintf(U.ver, sizeof U.ver, "%d.%d", maj, min);
    LOG("update: this is %s, the newest is %s", BRW_VERSION, U.ver);
    if (VER_NUM(maj, min, patch) <= MY_VERSION || U.n == 0) return U_NONE;
#ifndef __ANDROID__ /* (Android makes its pack from the disc files itself) */
    char p[300];
    u32 mine = 0;
    u8 id[32];
    where("data/pack.bin", p, sizeof p);
    if (!pack_id(p, &mine, id) || (int)mine < disc) {
        LOG("update: needs disc data %d, here is %u", disc, (unsigned)mine);
        return U_DISC;
    }
#else
    (void)disc;
#endif
    return U_LOAD;
}

/* ---------------------------------------------------------------- the files */
typedef struct { FILE *f; br_sha256_context h; u32 n, max; int full; } Save;
static int save_sink(void *ctx, const u8 *d, u32 n) {
    Save *s = ctx;
    if (s->n + n > s->max) return 0;
    if (fwrite(d, 1, n, s->f) != n) return s->full = 1, 0;
    br_sha256_update(&s->h, d, n);
    s->n += n, U.got += n;
    return 1;
}
static int fetch_once(const UpFile *u, int *damaged) {
    char tmp[310];
    snprintf(tmp, sizeof tmp, "%s.new", u->dst);
    Save s;
    memset(&s, 0, sizeof s);
    s.max = u->size;
    s.f = fopen(tmp, "wb");
    if (!s.f) return snprintf(U.err, sizeof U.err, "cannot write %.80s", tmp), 0;
    br_sha256_init(&s.h);
    setvbuf(s.f, NULL, _IOFBF, 64 * 1024);
    for (int tries = 0; tries < 6 && s.n < s.max && !U.cancel && !s.full; tries++) { /* (a broken connection goes on where it stopped) */
        u32 was = s.n;
        HttpReq q = {0, 15.0, s.n, &U.cancel, save_sink, &s, ""};
        if (tries) net_nap(1000);
        if (http_get(u->url, &q) <= 0) snprintf(U.err, sizeof U.err, "%s", q.err);
        if (s.n > was) tries = 0;
    }
    int ok = fclose(s.f) == 0 && !s.full;
    u8 sha[32];
    br_sha256_out(&s.h, sha);
    if (!ok) snprintf(U.err, sizeof U.err, "no room on the card / disk");
    else if (s.n != s.max) ok = 0;
    else if (memcmp(sha, u->sha, 32)) ok = 0, *damaged = 1, snprintf(U.err, sizeof U.err, "a file came through damaged");
    LOG("update: %s: %u of %u bytes, %s", tmp, (unsigned)s.n, (unsigned)s.max, ok ? "ok" : U.err);
    return ok;
}
static int fetch(const UpFile *u) {
    for (int k = 0; k < 2; k++) { /* (damaged on the way: once more from the start) */
        int damaged = 0;
        u32 at = U.got;
        if (fetch_once(u, &damaged)) return 1;
        if (!damaged) return 0;
        U.got = at;
    }
    return 0;
}
static void drop_new(void) {
    for (int i = 0; i < U.n; i++) {
        char tmp[310];
        snprintf(tmp, sizeof tmp, "%s.new", U.f[i].dst);
        remove(tmp);
    }
}
#ifndef __ANDROID__
static int put_in_place(const UpFile *u) {
    char tmp[310], old[310];
    snprintf(tmp, sizeof tmp, "%s.new", u->dst);
    snprintf(old, sizeof old, "%s.old", u->dst);
    remove(old);
    rename(u->dst, old); /* (Windows: a running program can be renamed, not deleted) */
    if (rename(tmp, u->dst)) {
        rename(old, u->dst);
        LOG("update: cannot replace %s", u->dst);
        return 0;
    }
    remove(old);
    return 1;
}
#endif

/* ---------------------------------------------------------------- the thread */
static void work(void) {
    static char txt[8192];
    Text t = {txt, 0, sizeof txt};
    double t0 = plat_time();
    int st = U_NONE;
    if (!(U.net = net_up(CHECK_SECS, &U.cancel))) {
        LOG("update: no network");
    } else {
        HttpReq q = {U.give_up, CHECK_SECS, 0, &U.cancel, text_sink, &t, ""};
        if (http_get(U.list_url, &q) == 200) st = read_list(txt);
        else snprintf(U.err, sizeof U.err, "%s", q.err);
        LOG("update: checked in %.2f s%s%s", plat_time() - t0, U.err[0] ? ": " : "", U.err);
        if (U.cancel) st = U_NONE;
        U.err[0] = 0;
        if (st == U_LOAD) {
            U.state = U_LOAD;
            int ok = 1;
            for (int i = 0; i < U.n && ok; i++) ok = fetch(&U.f[i]);
            if (ok && !U.cancel) {
#ifdef __ANDROID__
                char tmp[310];
                snprintf(tmp, sizeof tmp, "%s.new", U.f[0].dst);
                st = rename(tmp, U.f[0].dst) ? U_FAILED : U_INSTALL;
#else
                U.state = U_PLACE;
                for (int pass = 0; pass < 2; pass++) /* (the program last) */
                    for (int i = 0; i < U.n && ok; i++)
                        if ((strcmp(U.f[i].dst, U.prog) == 0) == pass) ok = put_in_place(&U.f[i]);
                st = ok ? U_DONE : U_FAILED;
#endif
            } else {
                st = U.cancel ? U_NONE : U_FAILED;
                drop_new();
            }
        }
    }
    U.state = st;
    U.over = 1;
}

/* ---------------------------------------------------------------- the screen */
static void box(f32 x, f32 y, f32 w, f32 h, u32 c) { r_quad2d(x, y, w, h, 0, 0, 0, 1, 1, c); }
static void mid(const char *s, f32 y, f32 k, u32 c) {
    int sw, sh;
    plat_size(&sw, &sh);
    k = MIN(k, (f32)sw * 0.92f / MAX(1.0f, font_width(s, 1.0f)));
    font_draw_shadow(s, ((f32)sw - font_width(s, k)) * 0.5f, y, k, c);
}
static f32 g_rate; /* (bytes a second, smoothed) */
static void screen(double t) {
    int sw, sh;
    char s[96];
    plat_size(&sw, &sh);
    f32 u = (f32)sh / 240.0f, cy = (f32)sh * 0.5f;
    Mat4 id = m4_identity();
    r_frame_begin(&id, &id, 0x101830, 1e6f, 2e6f);
    r_begin_2d(sw, sh);
    const u32 white = 0xffffffff, dim = 0x93a0bcff, gold = 0xffd23cff;
    int st = U.state;
    if (st <= U_NONE) {
        mid("CHECKING FOR UPDATES", cy - 18 * u, 2.0f * u, white);
        for (int i = 0; i < 5; i++) { /* five studs, one after the other lit */
            f32 l = 0.5f + 0.5f * cosf((f32)t * 7.0f - (f32)i * 0.9f), d = 7 * u;
            box((f32)sw * 0.5f + ((f32)i - 2.0f) * 14 * u - d * 0.5f, cy + 8 * u - l * 2 * u, d, d, l > 0.6f ? gold : 0x3a486eff);
        }
        snprintf(s, sizeof s, "VERSION %s     ANY BUTTON: SKIP", BRW_VERSION);
        mid(s, (f32)sh - 20 * u, 1.0f * u, dim);
    } else if (st == U_LOAD || st == U_PLACE || st == U_INSTALL) {
        f32 k = U.total ? (f32)((double)U.got / U.total) : 0.0f, w = (f32)sw * 0.78f, h = 20 * u, x = ((f32)sw - w) * 0.5f, y = cy - 4 * u, b = 2 * u;
        if (st != U_LOAD) k = 1.0f;
        snprintf(s, sizeof s, "NEW VERSION %s", U.ver);
        mid(s, cy - 58 * u, 2.6f * u, gold);
        mid(st == U_LOAD ? "DOWNLOADING" : st == U_PLACE ? "PUTTING IT IN PLACE - DO NOT TURN OFF" : "INSTALLING - ANSWER YES", cy - 26 * u, 1.4f * u, white);
        box(x - b, y - b, w + 2 * b, h + 2 * b, white);
        box(x, y, w, h, 0x1c2748ff);
        box(x, y, w * k, h, 0x36b44aff);
        box(x, y, w * k, h * 0.35f, 0x5cd46eff);
        if (st == U_LOAD) { /* a bright band runs along the finished part: it is alive also when the net is slow */
            f32 bw = 16 * u, p = fmodf((f32)t * 90.0f * u, w + bw) - bw, x0 = MAX(p, 0.0f), x1 = MIN(p + bw, w * k);
            if (x1 > x0) box(x + x0, y, x1 - x0, h, 0xffffff50);
        }
        snprintf(s, sizeof s, "%d%%", (int)(k * 100.0f));
        mid(s, y + h * 0.5f - 3.5f * 1.8f * u, 1.8f * u, white);
        if (st == U_LOAD) {
            f32 left = g_rate > 2000.0f ? (f32)(U.total - U.got) / g_rate : -1.0f;
            int n = snprintf(s, sizeof s, "%.1f OF %.1f MB", U.got / 1048576.0, U.total / 1048576.0);
            if (left >= 0) snprintf(s + n, sizeof s - (size_t)n, left < 90 ? "     %.0f SECONDS LEFT" : "     %.0f MINUTES LEFT", left < 90 ? ceilf(left) : ceilf(left / 60.0f));
            mid(s, y + h + 10 * u, 1.3f * u, white);
            mid(KEY_SKIP ": PLAY NOW, UPDATE NEXT TIME", (f32)sh - 20 * u, 1.0f * u, dim);
        }
    } else if (st == U_DONE) {
        snprintf(s, sizeof s, "UPDATED TO %s", U.ver);
        mid(s, cy - 26 * u, 2.6f * u, 0x5cd46eff);
#ifdef _WIN32
        mid("STARTING ...", cy + 6 * u, 1.4f * u, white);
#else
        mid("PRESS A - THEN START THE GAME AGAIN", cy + 6 * u, 1.4f * u, white);
#endif
    } else {
        mid(st == U_DISC ? "THERE IS A NEW VERSION" : "THE UPDATE DID NOT WORK", cy - 26 * u, 2.0f * u, gold);
        mid(st == U_DISC ? "IT NEEDS NEW DISC DATA - MADE ON A PC" : U.err, cy, 1.2f * u, white);
        mid("STARTING THE GAME", cy + 20 * u, 1.2f * u, dim);
    }
    r_end_2d();
    r_frame_end();
}

static int shot(void) { /* test: BRW_UPDATE_SHOT=<file> - the screen as a picture once the bar is past BRW_UPDATE_SHOT_AT % (or in that state: "s4") */
    static int done;
    const char *p = plat_getenv("BRW_UPDATE_SHOT"), *at = plat_getenv("BRW_UPDATE_SHOT_AT");
    if (!p || done) return 0;
    char file[256];
    snprintf(file, sizeof file, "%s", p);
    if (at && at[0] == 's' ? U.state != atoi(at + 1) : U.state != U_LOAD || U.got * 100.0 < (double)U.total * (at ? atoi(at) : 40)) return 0;
    int w, h;
    plat_size(&w, &h);
    r_screenshot(file, w, h);
    LOG("update: shot %s", file);
    return done = 1;
}

static void quit_now(void) {
    plat_shutdown();
    exit(0);
}

const char k_version_mark[] = "brw-version:" BRW_VERSION ";"; /* (tools/make_release.py finds it in the program) */

void update_run(const char *argv0) {
    const char *url = plat_getenv("BRW_UPDATE_URL"); /* (test: another list - it must carry our signature all the same) */
    char p[512];
    LOG("version %s", k_version_mark + 12);
    snprintf(U.prog, sizeof U.prog, "%s", PROGRAM);
#ifdef _WIN32
    (void)argv0;
    DWORD pn = GetModuleFileNameA(NULL, U.prog, sizeof U.prog);
    if (!pn || pn >= sizeof U.prog) return;
    snprintf(p, sizeof p, "%s.old", U.prog);
    remove(p); /* (the last update's old program) */
#else
    if (argv0 && strchr(argv0, ':') && (strstr(argv0, ".3dsx") || strstr(argv0, ".dol")) && strlen(argv0) < sizeof U.prog) snprintf(U.prog, sizeof U.prog, "%s", argv0);
#endif
#ifdef __ANDROID__
    snprintf(U.prog, sizeof U.prog, "%s/update.apk", plat_getenv("BRW_FILES"));
    remove(U.prog);
#endif
    if (plat_getenv("BRW_NOUPDATE")) return;
    if (!url) {
        if (plat_getenv("BRW_SHOT")) return; /* (a test run) */
#ifdef BRW_DEV
        return; /* (the dev build is newer than any release) */
#endif
#if !defined(__ANDROID__) && !defined(GEKKO) && !defined(__3DS__)
        snprintf(p, sizeof p, "%s/own.bin", plat_data_root());
        FILE *f = fopen(p, "rb"); /* (the PC: only a release) */
        if (!f) return;
        fclose(f);
#endif
    }
    (void)p;
    snprintf(U.list_url, sizeof U.list_url, "%s", url ? url : LIST_URL);
    Input in;
    memset(&in, 0, sizeof in);
    double t0 = plat_time(), t_end = 0, last = t0;
    u32 last_got = 0;
    U.give_up = t0 + CHECK_SECS;
    if (!net_thread(work)) return;
    U.started = 1;
    int frames = 0;
    for (;;) {
        double now = plat_time();
        int st = U.state;
        plat_poll(&in);
        if (in.quit) {
            U.cancel = 1;
            quit_now();
        }
        if (frames++ < 3) in.pressed = 0, in.any = 0; /* (the button that started the game) */
        if (st == U_CHECK && (in.any || in.pressed || now > U.give_up + 0.5)) { /* skipped, or no answer in time: on with the game */
            U.cancel = 1;
            LOG("update: %s", now > U.give_up ? "no answer in time" : "skipped");
            break;
        }
        if (st == U_NONE) break;
        if (st == U_LOAD && (in.pressed & (BTN_B | BTN_BACK))) {
            U.cancel = 1;
            while (!U.over) net_nap(10);
            break;
        }
        if (now - last > 0.5) {
            f32 r = (f32)((U.got > last_got ? U.got - last_got : 0) / (now - last));
            g_rate = g_rate > 0 ? g_rate + (r - g_rate) * 0.15f : r;
            last = now, last_got = U.got;
        }
#ifdef __ANDROID__
        if (st == U_INSTALL) { /* the system asks the player and ends this program itself; refused: on with the game */
            static int asked;
            int ok = asked || plat_apk_install(U.f[0].dst);
            asked = 1;
            if (!ok || plat_apk_state() < 0) snprintf(U.err, sizeof U.err, "IT WAS NOT INSTALLED"), U.state = U_FAILED;
        }
#endif
        if (st == U_DONE || st == U_DISC || st == U_FAILED) {
            if (!t_end) t_end = now, LOG("update: %s", st == U_DONE ? "done" : st == U_DISC ? "needs new disc data" : U.err);
#ifdef _WIN32
            if (now - t_end > 1.2 && st == U_DONE) {
                STARTUPINFOA si;
                PROCESS_INFORMATION pi;
                memset(&si, 0, sizeof si);
                si.cb = sizeof si;
                static char cmd[2048];
                snprintf(cmd, sizeof cmd, "%s", GetCommandLineA());
                net_thread_end();
                net_down();
                plat_shutdown();
                CreateProcessA(U.prog, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
                exit(0);
            }
#else
            if (st == U_DONE && now - t_end > 0.5 && (in.pressed || in.any || now - t_end > 60.0 || plat_getenv("BRW_UPDATE_URL"))) {
                net_thread_end();
                net_down();
                quit_now();
            }
#endif
            if (st != U_DONE && now - t_end > 3.5) break;
        }
        screen(now - t0);
        int s = shot();
        plat_swap();
        if (s && plat_getenv("BRW_UPDATE_SHOT_QUIT")) quit_now();
    }
}

void update_end(void) {
    if (!U.started) return;
    double t0 = plat_time();
    U.cancel = 1;
    while (!U.over && plat_time() - t0 < 1.5) net_nap(10);
    if (!U.over) {
        LOG("update: the network still holds its thread - left behind");
        return;
    }
    net_thread_end();
    if (U.net) net_down();
    U.started = 0;
}
