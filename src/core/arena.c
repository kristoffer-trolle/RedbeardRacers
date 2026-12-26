#include "arena.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

FILE *g_log_file; /* PC, real play: the log also goes to brw_log.txt by the exe (platform_sdl.c), so a rare fault leaves a trace */

#ifdef GEKKO
#include <unistd.h>
#endif
void plat_log_line(const char *line); /* platform_*.c: the loading screen gets a turn (PC: the slideshow, loadshow.h) */
double plat_time(void);
const char *plat_getenv(const char *key);

/* ---- 16-12: the rolling log (base.h) ---- */
static int g_roll, g_live = 1, g_sec_n, g_dropped;
static long g_roll_n;
static double g_flush_t, g_sync_t, g_sec_t;
static char g_roll_path[160], g_roll_old[160];
static int looks_bad(const char *s) {
    return strstr(s, "full") || strstr(s, "rror") || strstr(s, "cannot") || strstr(s, "fail") || strstr(s, "missing") || strstr(s, "crash");
}
static void roll_flush(double t, int sync) {
    fflush(g_log_file);
    g_flush_t = t;
#ifdef GEKKO
    if (sync) fsync(fileno(g_log_file)), g_sync_t = t; /* (libfat: only a sync puts the file's size on the card) */
#else
    (void)sync;
#endif
}
void log_rolling(const char *path, const char *old) {
    snprintf(g_roll_path, sizeof g_roll_path, "%s", path);
    snprintf(g_roll_old, sizeof g_roll_old, "%s", old);
    remove(g_roll_old);
    rename(g_roll_path, g_roll_old); /* (the last game's log: kept as the old one) */
    g_log_file = fopen(g_roll_path, "w");
    g_roll = g_log_file != NULL, g_roll_n = 0, g_live = 1;
}
void log_live(int on) {
    g_live = on;
    if (g_log_file && g_roll) roll_flush(plat_time(), 1);
}
static void log_roll_line(const char *buf) {
    double t = plat_time();
    int bad = looks_bad(buf);
    if (!g_live && !bad) { /* (in the game: a line every frame must not fill the card - at most 20 a second) */
        if (t - g_sec_t >= 1.0) {
            if (g_dropped) g_roll_n += fprintf(g_log_file, "(%d lines left out)\n", g_dropped);
            g_sec_t = t, g_sec_n = 0, g_dropped = 0;
        }
        if (++g_sec_n > 20) { g_dropped++; return; }
    }
    g_roll_n += fprintf(g_log_file, "%s\n", buf);
    if (g_roll_n > LOG_CAP) { /* full: it becomes the old one, a new one starts */
        fclose(g_log_file);
        remove(g_roll_old);
        rename(g_roll_path, g_roll_old);
        g_log_file = fopen(g_roll_path, "w");
        g_roll_n = 0;
        if (!g_log_file) { g_roll = 0; return; }
    }
    if (bad || t - g_flush_t > (g_live ? 0.2 : 5.0)) roll_flush(t, bad || t - g_sync_t > (g_live ? 1.0 : 30.0));
}

/* file reading totals (the loading log: how much of the start-up is the SD card) */
double g_io_time;
u32 g_io_files, g_io_kb;
#if defined(GEKKO) || defined(__3DS__)
static double g_log_t0;
#endif

void log_msg(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
#if defined(GEKKO) || defined(__3DS__) /* (seconds since the start in front of every line: where does the loading time go) */
    if (g_log_t0 == 0) g_log_t0 = plat_time();
    int o = snprintf(buf, sizeof buf, "%6.2f ", plat_time() - g_log_t0);
#else
    int o = 0;
#endif
    vsnprintf(buf + o, sizeof buf - o, fmt, ap);
    va_end(ap);
#ifndef __3DS__ /* (the 3DS's stdout is the bottom screen: only the latest line, via plat_log_line) */
#ifdef GEKKO /* (libogc turns the '\n' it is given into '\r' in place - puts' own "\n" is a constant the linker shares with other texts) */
    char line[sizeof buf + 1];
    size_t ln = (size_t)snprintf(line, sizeof line, "%s", buf);
    line[ln] = '\n';
    fwrite(line, 1, ln + 1, stdout);
#else
    puts(buf);
#endif
    fflush(stdout);
#endif
    if (g_log_file && g_roll) {
        log_roll_line(buf);
    } else if (g_log_file) {
        static long written;
        if (written < 4L << 20) { /* (at most 4 MB) */
            written += fprintf(g_log_file, "%s\n", buf);
            fflush(g_log_file);
#ifdef GEKKO
            fsync(fileno(g_log_file)); /* libfat: the file's size only reaches the SD card on sync - a crash keeps every line */
#endif
        }
    }
    plat_log_line(buf);
}

void arena_init(Arena *a, void *mem, size_t size, const char *name) {
    a->base = (u8 *)mem;
    a->size = size;
    a->used = a->peak = 0;
    a->name = name;
}

void *arena_alloc(Arena *a, size_t size, size_t align) {
    size_t at = ALIGN_UP((size_t)(a->base + a->used), align) - (size_t)a->base;
    if (UNLIKELY(at + size > a->size)) {
        LOG("arena '%s' full: want %u, used %u/%u", a->name, (unsigned)size, (unsigned)a->used,
            (unsigned)a->size);
        return NULL;
    }
    a->used = at + size;
    if (a->used > a->peak) a->peak = a->used;
    return a->base + at;
}

void *arena_load_file(Arena *a, const char *path, size_t *out_size) { return arena_load_file_max(a, path, out_size, 0); }

/* The data in one to three files (tools/make_pack.py) - Wii / 3DS / Android TV, and a PC release - where every fopen would walk the
 * SD card's directories: own.bin (our own voices, sounds, texts, loading pictures), music.bin (our own songs + the radio) and
 * pack.bin (what was made from the disc). The game's update replaces the first two (net/update.c). Files in them are read
 * with one seek + read; a name in none of them is not there at all (no SD access). A data folder without own.bin / music.bin
 * (all in pack.bin but the loose music/, radio/ and load/) works as well. */
#define PACK_NAME 48
#define NPACK 3
typedef struct {
    FILE *f, *bg;  /* (bg: the background reader's own handle, arena_read_into) */
    const u8 *idx; /* n entries of {u32 off, u32 size, char name[48]}, little endian, sorted by name */
    u32 n;
    char path[560];
} Pack;
static Pack g_packs[NPACK];
static const char *const k_pack[NPACK] = {"own.bin", "music.bin", "pack.bin"};
static int g_pack_on;
static char g_proot[512];
static size_t g_prlen;

static u32 le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

static void pack_open(Arena *a, Pack *p, const char *root, const char *name) {
    snprintf(p->path, sizeof p->path, "%s/%s", root, name);
    FILE *f = fopen(p->path, "rb");
    u8 h[8];
    if (!f) return;
    u32 n = fread(h, 1, 8, f) == 8 && !memcmp(h, "BRP1", 4) ? le32(h + 4) : 0;
    size_t mark = arena_mark(a), len = (size_t)n * (8 + PACK_NAME);
    u8 *idx = n && n < 20000 ? (u8 *)arena_alloc(a, len, 4) : NULL;
    if (!idx || fread(idx, 1, len, f) != len) {
        arena_reset_to(a, mark);
        fclose(f);
        LOG("%s: cannot be read", name);
        return;
    }
    p->f = f, p->idx = idx, p->n = n, g_pack_on = 1;
    LOG("%s: %u files", name, (unsigned)n);
}
void arena_pack_open(Arena *a, const char *root) {
#if !defined(GEKKO) && !defined(__3DS__) && !defined(__ANDROID__) /* (the PC: only a release's data; the repo's own data folder is read loose) */
    char own[600];
    snprintf(own, sizeof own, "%s/own.bin", root);
    FILE *f = fopen(own, "rb");
    if (!f) return;
    fclose(f);
#endif
    for (int i = 0; i < NPACK; i++) pack_open(a, &g_packs[i], root, k_pack[i]);
    snprintf(g_proot, sizeof g_proot, "%s/", root);
    g_prlen = strlen(g_proot);
}

/* -1 = not a pack path (read the file itself), 0 = not in the packs (no such file), 1 = found */
static int pack_find(const char *path, Pack **pk, u32 *off, u32 *size) {
    if (!g_pack_on || strncmp(path, g_proot, g_prlen)) return -1;
    const char *rel = path + g_prlen;
    for (int i = 0; i < NPACK; i++) {
        u32 lo = 0, hi = g_packs[i].n;
        while (lo < hi) {
            u32 mid = (lo + hi) / 2;
            const u8 *e = g_packs[i].idx + (size_t)mid * (8 + PACK_NAME);
            int c = strncmp((const char *)e + 8, rel, PACK_NAME);
            if (c == 0) {
                *pk = &g_packs[i];
                *off = le32(e);
                *size = le32(e + 4);
                return 1;
            }
            if (c < 0) lo = mid + 1;
            else hi = mid;
        }
    }
    if (!g_packs[1].f && (!strncmp(rel, "music/", 6) || !strncmp(rel, "radio/", 6))) return -1; /* (these lie loose then) */
    if (!g_packs[0].f && !strncmp(rel, "load/", 5)) return -1;
    return 0;
}

/* a data file to read piece by piece: a handle of its own, at the file's first byte (in a pack: not at 0 - *base, where ftell is
 * then) and its size. NULL = no such file. Any thread */
FILE *arena_fopen(const char *path, u32 *base, u32 *size) {
    Pack *p;
    u32 off = 0, n = 0;
    int pk = pack_find(path, &p, &off, &n);
    if (pk == 0) return NULL;
    FILE *f = fopen(pk == 1 ? p->path : path, "rb");
    if (!f) return NULL;
    if (pk < 0 && size) {
        fseek(f, 0, SEEK_END);
        n = (u32)ftell(f);
        fseek(f, 0, SEEK_SET);
    } else if (pk == 1 && fseek(f, (long)off, SEEK_SET)) {
        fclose(f);
        return NULL;
    }
    if (base) *base = off;
    if (size) *size = n;
    return f;
}
/* is it there (nothing is opened when the packs know) */
int arena_file_there(const char *path) {
    Pack *p;
    u32 off, n;
    int pk = pack_find(path, &p, &off, &n);
    if (pk >= 0) return pk;
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/* keep > 0: only if `keep` bytes stay free after it (one open instead of a size probe + a load) */
static void log_file(const char *path) { /* round 68: BRW_LOGFILES=1 logs every data file the game opens (which files ship) */
    static int on = -1;
    if (on < 0) on = plat_getenv("BRW_LOGFILES") != NULL;
    if (on) LOG("file: %s", path);
}

void *arena_load_file_max(Arena *a, const char *path, size_t *out_size, size_t keep) {
    double t = plat_time();
    log_file(path);
    Pack *pp;
    u32 poff, psize;
    int pk = pack_find(path, &pp, &poff, &psize);
    if (pk == 0) return NULL;
    if (pk == 1) {
        size_t mark = arena_mark(a);
        void *p = psize > 0 && (!keep || a->used + (size_t)psize + 64 + keep <= a->size) ? arena_alloc(a, psize, 32) : NULL;
        if (p && (fseek(pp->f, (long)poff, SEEK_SET) || fread(p, 1, psize, pp->f) != psize)) {
            arena_reset_to(a, mark);
            p = NULL;
        }
        if (p && out_size) *out_size = psize;
        g_io_files++;
        g_io_kb += psize >> 10;
        g_io_time += plat_time() - t;
        return p;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        g_io_time += plat_time() - t;
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    size_t mark = arena_mark(a);
    void *p = n > 0 && (!keep || a->used + (size_t)n + 64 + keep <= a->size) ? arena_alloc(a, (size_t)n, 32) : NULL;
    if (p && fread(p, 1, (size_t)n, f) != (size_t)n) {
        arena_reset_to(a, mark);
        p = NULL;
    }
    fclose(f);
    if (p && out_size) *out_size = (size_t)n;
    g_io_files++;
    g_io_kb += (u32)(n > 0 ? n : 0) >> 10;
    g_io_time += plat_time() - t;
    return p;
}

/* round 69e (the voice bank): a file's size without reading it (pack index / the file itself). 0 = no such file */
u32 arena_file_size(const char *path) {
    Pack *pp;
    u32 off, size;
    int pk = pack_find(path, &pp, &off, &size);
    if (pk == 0) return 0;
    if (pk == 1) return size;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n > 0 ? (u32)n : 0;
}

/* round 75: the same from the main thread (the pack through the main handle) - the sound loader reads a packed sound
 * into the end of its own block and unpacks it in place */
int arena_read_main(const char *path, void *dst, u32 size) {
    double t = plat_time();
    log_file(path);
    Pack *pp;
    u32 off, psize;
    int pk = pack_find(path, &pp, &off, &psize);
    int ok = 0;
    if (pk == 1) ok = psize >= size && fseek(pp->f, (long)off, SEEK_SET) == 0 && fread(dst, 1, size, pp->f) == size;
    else if (pk < 0) {
        FILE *f = fopen(path, "rb");
        if (f) ok = fread(dst, 1, size, f) == size, fclose(f);
    }
    g_io_files++;
    g_io_kb += size >> 10;
    g_io_time += plat_time() - t;
    return ok;
}

/* reads `size` bytes of a file into dst - from a background job: the packs are read through their own handles (the main
 * thread's keep their position). 1 = done */
int arena_read_into(const char *path, void *dst, u32 size) {
    log_file(path);
    Pack *pp;
    u32 off, psize;
    int pk = pack_find(path, &pp, &off, &psize);
    if (pk == 0 || (pk == 1 && psize < size)) return 0;
    if (pk == 1) {
        if (!pp->bg) pp->bg = fopen(pp->path, "rb");
        return pp->bg && fseek(pp->bg, (long)off, SEEK_SET) == 0 && fread(dst, 1, size, pp->bg) == size;
    }
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int ok = fread(dst, 1, size, f) == size;
    fclose(f);
    return ok;
}
