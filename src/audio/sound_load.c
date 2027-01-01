#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "../platform/platform.h"

size_t snd_keep;

/* .bra: "BRA1", u32 rate, u32 nsamples, u32 channels, pad to 32, s16 samples (target endian).
 * Round 75: "BRA2" = the same packed 3.4x smaller (tools/bra_adpcm.c: 1024-sample blocks of 596 bytes, 16-sample frames
 * with a step and one of 4 predictors, 4-bit residuals). They are unpacked to 16-bit when loaded - the RAM use is the
 * same, the SD card / download is smaller. A block decodes on its own (windows from the middle of a tune). */
#define BRA_BLK 1024

static const u16 k_bst[32] = {1, 1, 2, 3, 4, 6, 8, 11, 16, 23, 32, 45, 64, 91, 128, 181, 256, 362, 512, 724, 1024, 1448,
                              2048, 2896, 4096, 5793, 8192, 11585, 16384, 23170, 32768, 46341};

static int c16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }
static int le16(const u8 *p) { return (s16)(p[0] | p[1] << 8); }

/* one block (copied out first by the caller - the output may overwrite the packed data after it) */
void bra_decode_block(const u8 *in, s16 *out) {
    int h1 = le16(in), h2 = le16(in + 2), cp[4][2];
    for (int k = 0; k < 4; k++) cp[k][0] = le16(in + 4 + k * 4), cp[k][1] = le16(in + 6 + k * 4);
    const u8 *f = in + 20;
    for (int fr = 0; fr < BRA_BLK / 16; fr++, f += 9) {
        int st = k_bst[f[0] & 31], c1 = cp[(f[0] >> 5) & 3][0], c2 = cp[(f[0] >> 5) & 3][1];
        for (int t = 0; t < 16; t++) {
            int q = (f[1 + t / 2] >> (t & 1 ? 4 : 0)) & 15;
            if (q & 8) q -= 16;
            int r = c16(c16((c1 * h1 + c2 * h2) >> 11) + q * st);
            h2 = h1, h1 = r;
            *out++ = (s16)r;
        }
    }
}

/* nb packed blocks at `in` -> 16-bit at `out`, at most n samples; `out` may lie before `in` in the same buffer as long as
 * the output of block b never reaches block b+1's data (true for the layouts below) */
static void bra_blocks(const u8 *in, u32 nb, s16 *out, u32 n) {
    u8 bb[BRA_BBYTES]; /* (on the stack) */
    s16 tt[BRA_BLK];
    for (u32 b = 0; b < nb && b * BRA_BLK < n; b++) {
        memcpy(bb, in + (size_t)b * BRA_BBYTES, BRA_BBYTES);
        bra_decode_block(bb, tt);
        u32 m = MIN((u32)BRA_BLK, n - b * BRA_BLK);
        memcpy(out + (size_t)b * BRA_BLK, tt, (size_t)m * 2);
    }
}

u32 bra_room(u32 fsize) {
    u32 nb = fsize > 32 ? (fsize - 32) / BRA_BBYTES + 1 : 1;
    u32 r = 128 + nb * BRA_BLK * 2;
    return (MAX(r, fsize + 64) + 31) & ~31u;
}

u32 bra_tail(u32 room, u32 fsize) { return (room - fsize) & ~31u; }

u32 snd_room(const char *path, u32 fsize, int main) {
#if BRW_VORBIS
    u8 hd[32];
    if (fsize >= 32 && (main ? arena_read_main(path, hd, 32) : arena_read_into(path, hd, 32)) && !memcmp(hd, "BRA3", 4)) {
        u32 n;
        memcpy(&n, hd + 8, 4);
        return ((32 + n * 2 + 31) & ~31u) + ((fsize + 63) & ~31u); /* (the samples end before the Ogg data starts) */
    }
#else
    (void)path, (void)main;
#endif
    return bra_room(fsize);
}

int bra_unpack(u8 *buf, u32 room, u32 fsize) {
    u8 *src = buf + bra_tail(room, fsize);
    if (fsize < 32) return 0;
    if (!memcmp(src, "BRA1", 4)) {
        memmove(buf, src, fsize);
        u32 n;
        memcpy(&n, buf + 8, 4);
        if (n > (fsize - 32) / 2) n = (fsize - 32) / 2, memcpy(buf + 8, &n, 4); /* (21-12: a cut-off file - not the memory after it) */
        return 1;
    }
#if BRW_VORBIS
    if (!memcmp(src, "BRA3", 4)) { /* (PC: snd_room made the room - the samples end before src) */
        u32 h[2];
        memcpy(h, src + 4, 8);
        if ((size_t)32 + (size_t)h[1] * 2 > (size_t)(src - buf) || !vorb_decode(src + 32, fsize - 32, (s16 *)(buf + 32), h[1])) return 0;
        memset(buf, 0, 32);
        memcpy(buf, "BRA1", 4);
        memcpy(buf + 4, h, 8);
        u32 one = 1;
        memcpy(buf + 12, &one, 4);
        return 1;
    }
#endif
    if (memcmp(src, "BRA2", 4)) return 0;
    u8 hd[32];
    memcpy(hd, src, 32);
    u32 h[2];
    memcpy(h, hd + 4, 8); /* rate, n (our endianness) */
    u32 nb = (fsize - 32) / BRA_BBYTES, n = MIN(h[1], nb * BRA_BLK);
    bra_blocks(src + 32, nb, (s16 *)(buf + 32), n);
    memcpy(buf, "BRA1", 4);
    memcpy(buf + 4, hd + 4, 28);
    memcpy(buf + 8, &n, 4);
    return 1;
}

static const Sound *g_voice_set[1024]; /* (open addressing on the pointer) */
static int g_voices_off;
static int g_voices_kept;
void snd_voices(int on) {
    if (on && g_voices_off) LOG("voices on again (%d kept quiet while off)", g_voices_kept);
    g_voices_off = !on;
}
void snd_mark_voice(const Sound *s) {
    u32 k = ((u32)(uintptr_t)s >> 2) * 2654435761u >> 22;
    for (int i = 0; i < 1024; i++, k = (k + 1) & 1023) {
        if (g_voice_set[k] == s) return;
        if (!g_voice_set[k]) { g_voice_set[k] = s; return; }
    }
}
int vb_owns(const Sound *s);
int snd_voice_muted(const Sound *s) {
    if (!g_voices_off || !s) return 0;
    if (vb_owns(s)) return ++g_voices_kept, 1;
    u32 k = ((u32)(uintptr_t)s >> 2) * 2654435761u >> 22;
    for (int i = 0; i < 1024 && g_voice_set[k]; i++, k = (k + 1) & 1023)
        if (g_voice_set[k] == s) return ++g_voices_kept, 1;
    return 0;
}

char g_snd_lang[4];
const char *snd_lang_path(char *out, int n, const char *rel) {
    const char *dot = strrchr(rel, '.'), *slash = strrchr(rel, '/');
    if (!dot || (slash && dot < slash)) dot = rel + strlen(rel);
    snprintf(out, (size_t)n, "%.*s_%s%s", (int)(dot - rel), rel, g_snd_lang, dot);
    return out;
}

FILE *snd_fopen(const char *path, u32 *base, u32 *size) {
    if (g_snd_lang[0]) {
        char lp[300];
        FILE *f = arena_fopen(snd_lang_path(lp, sizeof lp, path), base, size);
        if (f) return f;
    }
    FILE *f = arena_fopen(path, base, size);
    if (!f && g_snd_lang[0] && strstr(path, "/music/")) { /* a song that is not there in his language: better in another than silence */
        static const char *const k_other[] = {"en", "da", "zh"};
        const char *dot = strrchr(path, '.');
        for (int i = 0; i < 3 && !f && dot; i++) {
            char lp[300];
            snprintf(lp, sizeof lp, "%.*s_%s%s", (int)(dot - path), path, k_other[i], dot);
            f = arena_fopen(lp, base, size);
        }
    }
    return f;
}

/* 21-12 (fix, the player's 3DS: Chinese chosen, Radio Bricks spoke Danish): for COUNTING clips/songs - only the chosen language's file.
 * An old file without the language ending (a deleted jingle still on the SD card) must not count */
int snd_there_lang(const char *path) {
    if (!g_snd_lang[0]) return arena_file_there(path);
    char lp[300];
    return arena_file_there(snd_lang_path(lp, sizeof lp, path));
}

Sound *snd_load(Arena *a, const char *root, const char *rel) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    if (g_snd_lang[0] && strstr(rel, "voice")) { /* (spoken: the chosen language's file first) */
        char lr[160];
        snprintf(path, sizeof path, "%s/%s", root, snd_lang_path(lr, sizeof lr, rel));
        if (arena_file_size(path) < 32) snprintf(path, sizeof path, "%s/%s", root, rel);
    }
    u32 fsize = arena_file_size(path);
    if (fsize < 32) return NULL;
    u32 room = snd_room(path, fsize, 1);
    if (snd_keep && a->used + (size_t)room + 64 + snd_keep > a->size) return NULL; /* (snd_keep: room for the world first) */
    size_t mark = arena_mark(a);
    u8 *d = (u8 *)arena_alloc(a, room, 32);
    if (!d || !arena_read_main(path, d + bra_tail(room, fsize), fsize) || !bra_unpack(d, room, fsize)) {
        arena_reset_to(a, mark);
        return NULL;
    }
    u32 h[2];
    memcpy(h, d + 4, 8);
    arena_reset_to(a, mark);
    d = (u8 *)arena_alloc(a, 32 + (size_t)h[1] * 2, 32); /* (the same address: hands the slack back) */
    Sound *s = (Sound *)arena_alloc(a, sizeof(Sound), 4);
    if (!s) return NULL;
    s->rate = h[0];
    s->n = h[1];
    if (strstr(rel, "voice")) snd_mark_voice(s);
    s->data = (const s16 *)(d + 32);
    return s;
}
