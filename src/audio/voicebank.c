/* the voice bank - see voicebank.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "voicebank.h"
#include "../platform/platform.h"

#define VB_SETS 96
#define VB_FILES 32
#define VB_SLOTS 2      /* per set: the one ready line + the spent one that may still be playing (round 69f: 1 ready, not 2) */
#define VB_FRESH 1
#define VB_GAP 0.08     /* s between two background reads: the radio / singer / save file get the reader in between */
#define VB_KEEP 8.0     /* a set asked for this lately keeps its line when another needs the room */
#define VB_BLOCKS (VB_SETS * VB_SLOTS)
#define VB_HOLD 6.0     /* a spent line is kept at most this long + its length / 0.6 - normally the speech queue frees it sooner (vb_done) */

enum { S_EMPTY, S_LOADING, S_FRESH, S_SPENT };

typedef struct {
    Sound s;
    u32 off, bytes; /* the block in the pool */
    double free_at;
    s8 file;
    u8 state;
} Slot;

struct VoiceSet {
    char fmt[64];
    u8 file[VB_FILES]; /* the numbers that exist */
    u32 size[VB_FILES];
    u32 room[VB_FILES]; /* the block each needs (snd_room: a BRA3 file's from its header) */
    int n;
    double asked;      /* when a line of it was last wanted */
    int only;          /* != 0: this file (its number + 1) and no other */
    int want;          /* asked for with none in memory: the next read */
    u32 said;          /* bit per file (index into file[]): said since the set was last gone through */
    Slot slot[VB_SLOTS];
};

static struct {
    u8 *pool;
    u32 size;
    char root[160];
    VoiceSet set[VB_SETS];
    int nset;
    struct { u32 off, len; } blk[VB_BLOCKS]; /* allocated blocks, sorted by offset */
    int nblk;
    double now;
    int late;          /* sets without a line at the start (the pool was full) */
    int rr;            /* round robin over the sets for the next read */
    double next_read;  /* no new read before this (VB_GAP) */
    struct {           /* the one background read */
        volatile int busy;
        int ok;
        VoiceSet *v;
        int slot;
        char path[240];
        void *dst;
        u32 bytes, fsize;
    } job;
    u32 rng;
} B;

static u32 vb_rand(void) {
    B.rng = B.rng * 1664525u + 1013904223u;
    return B.rng >> 8;
}

/* ---- the pool: first fit ---- */
static int pool_alloc(u32 len, u32 *off) {
    len = (len + 31) & ~31u;
    if (B.nblk >= VB_BLOCKS) return 0;
    u32 at = 0;
    int i = 0;
    for (; i <= B.nblk; i++) {
        u32 end = i < B.nblk ? B.blk[i].off : B.size;
        if (end >= at && end - at >= len) break;
        if (i < B.nblk) at = B.blk[i].off + B.blk[i].len;
    }
    if (i > B.nblk) return 0;
    memmove(&B.blk[i + 1], &B.blk[i], (size_t)(B.nblk - i) * sizeof B.blk[0]);
    B.blk[i].off = at, B.blk[i].len = len;
    B.nblk++;
    *off = at;
    return 1;
}

static void pool_free(u32 off) {
    for (int i = 0; i < B.nblk; i++)
        if (B.blk[i].off == off) {
            memmove(&B.blk[i], &B.blk[i + 1], (size_t)(B.nblk - i - 1) * sizeof B.blk[0]);
            B.nblk--;
            return;
        }
}

static void path_of(const VoiceSet *v, int fi, char *out, size_t n) {
    char rel[64];
    snprintf(rel, sizeof rel, v->fmt, (int)v->file[fi]);
    snprintf(out, n, "%s/%s", B.root, rel);
}

/* the read block is a whole .bra: "BRA1", u32 rate, u32 nsamples, pad to 32, then the samples (32-aligned) */
static int finish(Slot *sl, const u8 *d) {
    if (memcmp(d, "BRA1", 4)) return 0;
    u32 h[2];
    memcpy(h, d + 4, 8);
    sl->s.rate = h[0];
    sl->s.n = h[1];
    if (32 + (size_t)sl->s.n * 2 > sl->bytes) sl->s.n = (sl->bytes - 32) / 2;
    sl->s.data = (const s16 *)(d + 32);
    return 1;
}

/* a file of the set not said yet and not in memory (all said: start the round again) */
static int next_file(VoiceSet *v) {
    if (v->only) {
        for (int i = 0; i < v->n; i++) {
            if (v->file[i] != v->only - 1) continue;
            for (int k = 0; k < VB_SLOTS; k++) if (v->slot[k].state != S_EMPTY && v->slot[k].file == i) return -1;
            return i;
        }
        return -1;
    }
    for (int pass = 0; pass < 2; pass++) {
        int cand[VB_FILES], nc = 0;
        for (int i = 0; i < v->n; i++) {
            if (v->said & (1u << i)) continue;
            int in = 0;
            for (int k = 0; k < VB_SLOTS; k++) in |= v->slot[k].state != S_EMPTY && v->slot[k].file == i;
            if (!in) cand[nc++] = i;
        }
        if (nc) return cand[vb_rand() % (u32)nc];
        v->said = 0; /* gone through: again (but not the ones in memory) */
    }
    return -1;
}

static void job_main(void *arg) {
    (void)arg;
    u8 *d = (u8 *)B.job.dst; /* (round 75: packed sounds are unpacked here, in the background) */
    B.job.ok = arena_read_into(B.job.path, d + bra_tail(B.job.bytes, B.job.fsize), B.job.fsize) &&
               bra_unpack(d, B.job.bytes, B.job.fsize);
    B.job.busy = 0;
}

/* sets aside a block for a fresh line in slot k and reads it (now, or in the background). 1 = started */
static int load(VoiceSet *v, int k, int now_) {
    int fi = next_file(v);
    if (fi < 0) return 0;
    Slot *sl = &v->slot[k];
    u32 off;
    u32 room = v->room[fi];
    if (!pool_alloc(room, &off)) return 0;
    sl->off = off, sl->bytes = room, sl->file = (s8)fi;
    char path[240];
    path_of(v, fi, path, sizeof path);
    if (now_) {
        u8 *d = B.pool + off;
        if (arena_read_into(path, d + bra_tail(room, v->size[fi]), v->size[fi]) && bra_unpack(d, room, v->size[fi]) &&
            finish(sl, d)) {
            sl->state = S_FRESH;
            return 1;
        }
        pool_free(off);
        sl->state = S_EMPTY;
        return 0;
    }
    B.job.v = v, B.job.slot = k, B.job.dst = B.pool + off, B.job.bytes = sl->bytes, B.job.fsize = v->size[fi];
    snprintf(B.job.path, sizeof B.job.path, "%s", path);
    B.job.busy = 1;
    sl->state = S_LOADING;
    if (!plat_bg_run(job_main, NULL)) { /* another job (the radio, the save file) runs: next frame */
        B.job.busy = 0;
        B.job.v = NULL;
        pool_free(off);
        sl->state = S_EMPTY;
        return 0;
    }
    return 1;
}

void vb_init(Arena *a, const char *root, size_t pool) {
    memset(&B, 0, sizeof B);
    B.rng = 12345u;
    snprintf(B.root, sizeof B.root, "%s", root);
    if (TESTENV("BRW_VBPOOL")) pool = (size_t)atoi(TESTENV("BRW_VBPOOL")) << 10; /* test: a small pool (KB) */
    B.pool = (u8 *)arena_alloc(a, pool, 32);
    B.size = B.pool ? (u32)pool : 0;
    LOG("voice bank: %u KB pool", (unsigned)(B.size >> 10));
}

VoiceSet *vb_set(const char *fmt, int max) {
    if (!B.pool) return NULL;
    if (B.nset >= VB_SETS) { /* (21-12: said once - a set past the table was silent without a word) */
        static int told;
        if (!told++) LOG("voice bank: set table full (VB_SETS %d) - %s and later sets are silent", VB_SETS, fmt);
        return NULL;
    }
    VoiceSet *v = &B.set[B.nset];
    memset(v, 0, sizeof *v);
    char lfmt[64];
    if (g_snd_lang[0]) { /* (21-12: the chosen language's lines - "pir_n%d_en.bra" - when there are any) */
        char rel[64], path[240];
        snd_lang_path(lfmt, sizeof lfmt, fmt);
        int any = 0;
        for (int i = 0; i < max && !any; i++) {
            snprintf(rel, sizeof rel, lfmt, i);
            snprintf(path, sizeof path, "%s/%s", B.root, rel);
            any = arena_file_size(path) > 32;
        }
        if (any) fmt = lfmt;
    }
    snprintf(v->fmt, sizeof v->fmt, "%s", fmt);
    for (int i = 0; i < max && v->n < VB_FILES; i++) {
        char rel[64], path[240];
        snprintf(rel, sizeof rel, fmt, i);
        snprintf(path, sizeof path, "%s/%s", B.root, rel);
        u32 sz = arena_file_size(path);
        if (sz <= 32) continue;
        v->file[v->n] = (u8)i, v->size[v->n] = sz, v->room[v->n] = snd_room(path, sz, 1);
        v->n++;
    }
    if (!v->n) return NULL;
    B.nset++;
    if (!load(v, 0, 1)) B.late++; /* one line right away; the rest streams in (no room: read when it is asked for) */
    return v;
}

int vb_count(const VoiceSet *v) { return v ? v->n : 0; }

int vb_owns(const Sound *s) { /* (a line of the bank: snd_voices) */
    return (const u8 *)s >= (const u8 *)&B && (const u8 *)s < (const u8 *)(&B + 1);
}

const Sound *vb_pick(VoiceSet *v, u32 rnd) {
    if (!v) return NULL;
    v->asked = B.now;
    int c[VB_SLOTS], nc = 0;
    for (int k = 0; k < VB_SLOTS; k++)
        if (v->slot[k].state == S_FRESH && (!v->only || v->file[v->slot[k].file] == v->only - 1)) c[nc++] = k;
    if (!nc) { v->want = 1; return NULL; }
    v->want = 0;
    Slot *sl = &v->slot[c[rnd % (u32)nc]];
    sl->state = S_SPENT;
    sl->free_at = B.now + VB_HOLD + (sl->s.rate ? (double)sl->s.n / sl->s.rate / 0.6 : 0.0);
    v->said |= 1u << sl->file;
    return &sl->s;
}

void vb_only(VoiceSet *v, int file) {
    if (!v || v->only == file + 1) return;
    v->only = file + 1;
    for (int k = 0; k < VB_SLOTS; k++) /* the ready lines that are another's: out (a ready line is never playing) */
        if (v->slot[k].state == S_FRESH && v->file[v->slot[k].file] != file) pool_free(v->slot[k].off), v->slot[k].state = S_EMPTY;
    v->want = 1, v->asked = B.now;
}

void vb_done(const Sound *s) {
    if (!s || !B.pool) return;
    for (int i = 0; i < B.nset; i++)
        for (int k = 0; k < VB_SLOTS; k++) {
            Slot *sl = &B.set[i].slot[k];
            if (&sl->s == s && sl->state == S_SPENT) {
                sl->free_at = MIN(sl->free_at, B.now + 0.25); /* (a moment: the mixer / DSP may just be letting go of it) */
                return;
            }
        }
}

void vb_update(double now) {
    B.now = now;
    if (!B.pool) return;
    if (B.late) LOG("voice bank: %d of %d sets had no room for a line at the start (read when asked for)", B.late, B.nset), B.late = 0;
    if (B.job.v && !B.job.busy) { /* the background read is done */
        Slot *sl = &B.job.v->slot[B.job.slot];
        if (B.job.ok && finish(sl, B.pool + sl->off)) sl->state = S_FRESH;
        else {
            pool_free(sl->off);
            sl->state = S_EMPTY;
            B.job.v->said |= 1u << sl->file; /* (a broken file: skip it this round) */
        }
        B.job.v = NULL;
        B.next_read = now + VB_GAP;
    }
    for (int i = 0; i < B.nset; i++) /* spent lines that can no longer be playing: back to the pool */
        for (int k = 0; k < VB_SLOTS; k++) {
            Slot *sl = &B.set[i].slot[k];
            if (sl->state == S_SPENT && now >= sl->free_at) {
                pool_free(sl->off);
                sl->state = S_EMPTY;
            }
        }
    if (B.job.v || now < B.next_read || plat_bg_busy()) return;
    for (int i = 0; i < B.nset; i++) /* first the ones somebody asked for in vain */
        if (B.set[i].want) {
            double t = B.set[i].asked;
            vb_urgent(&B.set[i]);
            B.set[i].asked = t;
            if (B.job.v) { B.set[i].want = 0; return; }
        }
    /* the next read: the set with the fewest fresh lines first (round robin among equals) */
    int best = -1, bk = 0, bf = VB_FRESH;
    for (int j = 0; j < B.nset; j++) {
        int i = (B.rr + j) % B.nset, fresh = 0, empty = -1, has = 0;
        VoiceSet *v = &B.set[i];
        for (int k = 0; k < VB_SLOTS; k++) {
            fresh += v->slot[k].state == S_FRESH;
            has += v->slot[k].state != S_EMPTY && v->slot[k].state != S_SPENT;
            if (v->slot[k].state == S_EMPTY && empty < 0) empty = k;
        }
        if (empty < 0 || has >= MIN(VB_FRESH, v->n)) continue;
        if (fresh < bf) {
            bf = fresh, best = i, bk = empty;
            if (!fresh) break;
        }
    }
    if (best < 0) return;
    load(&B.set[best], bk, 0);
    B.rr = best + 1; /* (no room for it: the next one may fit) */
}

/* 17-12 (Basil-Brine): the pool is full right from the start (every set keeps its ready line: ~4 MB on PC), so a set
 * registered late may wait a long time for room. If v has no ready (or loading) line, the biggest ready line of some
 * other set goes - a ready line is never playing; that set reads a new one later, as after any pick - and v's line
 * is read in its place, in the background. At most one drop a call; cheap when v has a line. */
void vb_urgent(VoiceSet *v) {
    if (!v || !B.pool) return;
    v->asked = B.now;
    if (B.job.v || plat_bg_busy()) return;
    int empty = -1;
    for (int k = 0; k < VB_SLOTS; k++) {
        if (v->slot[k].state == S_FRESH || v->slot[k].state == S_LOADING) { v->want = 0; return; }
        if (v->slot[k].state == S_EMPTY && empty < 0) empty = k;
    }
    if (empty < 0 || load(v, empty, 0)) return;
    for (int n = 0; n < 6; n++) { /* the pool is full: out with the line whose set was asked longest ago (the biggest of them) */
        Slot *out = NULL;
        double at = B.now - VB_KEEP;
        for (int i = 0; i < B.nset; i++)
            for (int k = 0; k < VB_SLOTS; k++) {
                Slot *sl = &B.set[i].slot[k];
                if (&B.set[i] == v || sl->state != S_FRESH) continue;
                if (B.set[i].asked < at || (out && B.set[i].asked == at && sl->bytes > out->bytes)) out = sl, at = B.set[i].asked;
            }
        if (!out) return;
        pool_free(out->off);
        out->state = S_EMPTY;
        if (load(v, empty, 0)) return;
        if (B.job.v || plat_bg_busy()) return;
    }
}

void vb_stats(int *resident, int *loading, size_t *used, size_t *pool) {
    int r = 0, l = 0;
    for (int i = 0; i < B.nset; i++)
        for (int k = 0; k < VB_SLOTS; k++) {
            r += B.set[i].slot[k].state == S_FRESH || B.set[i].slot[k].state == S_SPENT;
            l += B.set[i].slot[k].state == S_LOADING;
        }
    size_t u = 0;
    for (int i = 0; i < B.nblk; i++) u += B.blk[i].len;
    if (resident) *resident = r;
    if (loading) *loading = l;
    if (used) *used = u;
    if (pool) *pool = B.size;
}
