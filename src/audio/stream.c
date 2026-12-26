/* Streamed sound (16-12-2026: "all our songs / radio pieces should always be loaded in pieces, whatever the
 * platform"): the shared part. A song is read from its file a small piece at a time (SND_STREAM_CHUNK samples), looped at
 * the end if asked, with a fade-in / fade-out applied here - so the platform backends (mixer_sdl.c, audio_3ds.c,
 * audio_wii.c) only have to hand the pieces to their hardware. Memory: a few small buffers, never the whole song.
 * The file: a .bra like the songs (BRA1/BRA2, read through MusDec; 22-12, before raw 16-bit samples: 3.4x bigger). */
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "../platform/platform.h"

/* ---- 21-12: the music streams' decoder (see audio.h) ---- */
int mus_open(MusDec *d, const char *path, f32 start_s, f32 len_s) {
    memset(d, 0, sizeof *d);
    u32 fsize = 0;
    d->f = snd_fopen(path, &d->base, &fsize);
    if (!d->f) return 0;
    u8 hd[32];
    if (fread(hd, 1, 32, d->f) != 32 || (memcmp(hd, "BRA1", 4) && memcmp(hd, "BRA2", 4) && (!BRW_VORBIS || memcmp(hd, "BRA3", 4)))) { mus_close(d); return 0; }
    d->packed = !memcmp(hd, "BRA2", 4);
    u32 h[2];
    memcpy(h, hd + 4, 8); /* (our endianness) */
    d->rate = h[0], d->n = h[1];
    if (!d->rate || !d->n) { mus_close(d); return 0; }
    u32 st = start_s > 0 ? (u32)(start_s * (f32)d->rate) : 0;
    if (d->packed) st &= ~1023u; /* (a block starts there: each unpacks on its own) */
    if (st >= d->n) st = 0;
    d->pos = st;
    d->end = len_s > 0 ? MIN(d->n, st + (u32)(len_s * (f32)d->rate)) : d->n;
#if BRW_VORBIS
    if (!memcmp(hd, "BRA3", 4)) { /* (PC: Ogg Vorbis after the header - vorbis.c) */
        d->vorb = fsize > 32 ? vorb_open_file(d->f, fsize - 32) : NULL;
        if (!d->vorb || (st && !vorb_seek(d->vorb, st))) { mus_close(d); return 0; }
        return 1;
    }
#endif
    fseek(d->f, (long)d->base + 32 + (long)(d->packed ? (st / 1024u) * BRA_BBYTES : st * 2u), SEEK_SET);
    return 1;
}
int mus_read(MusDec *d, s16 *out, int n) {
    if (!d->f) return 0;
    int got = 0;
    while (got < n && d->pos < d->end) {
        int want = (int)MIN((u32)(n - got), d->end - d->pos);
#if BRW_VORBIS
        if (d->vorb) {
            int k = vorb_read(d->vorb, out + got, want);
            if (k <= 0) { d->end = d->pos; break; }
            got += k, d->pos += (u32)k;
            continue;
        }
#endif
        if (!d->packed) {
            int k = (int)fread(out + got, 2, (size_t)want, d->f);
            if (k <= 0) { d->end = d->pos; break; }
            got += k, d->pos += (u32)k;
            continue;
        }
        if (d->blk_at >= d->blk_n) {
            u8 bb[BRA_BBYTES];
            if (fread(bb, 1, BRA_BBYTES, d->f) != BRA_BBYTES) { d->end = d->pos; break; }
            bra_decode_block(bb, d->blk);
            d->blk_n = 1024, d->blk_at = 0;
        }
        int k = (int)MIN((u32)want, d->blk_n - d->blk_at);
        memcpy(out + got, d->blk + d->blk_at, (size_t)k * 2);
        d->blk_at += (u32)k, got += k, d->pos += (u32)k;
    }
    return got;
}
void mus_close(MusDec *d) {
#if BRW_VORBIS
    vorb_close(d->vorb);
    d->vorb = NULL;
#endif
    if (d->f) fclose(d->f);
    d->f = NULL;
}
int mus_live(const MusDec *d) { return d->f != NULL; }
void mus_rewind(MusDec *d) {
    if (!d->f) return;
#if BRW_VORBIS
    if (d->vorb) vorb_seek(d->vorb, 0);
    else
#endif
        fseek(d->f, (long)d->base + 32, SEEK_SET);
    d->pos = 0, d->end = d->n, d->blk_n = d->blk_at = 0;
}
f32 snd_mus_len(const char *path) {
    FILE *f = snd_fopen(path, NULL, NULL);
    u32 h[3] = {0, 0, 0};
    if (!f) return 0;
    size_t k = fread(h, 4, 3, f);
    fclose(f);
    return k == 3 && h[1] ? (f32)h[2] / (f32)h[1] : 0.0f;
}

int sst_open(SndStream *s, const char *path, f32 vol, int loop) {
    memset(s, 0, sizeof *s);
    if (!mus_open(&s->d, path, 0, 0)) return 0;
    if (s->d.n < SND_STREAM_CHUNK) {
        mus_close(&s->d);
        return 0;
    }
    s->n = (long)s->d.n, s->rate = (int)s->d.rate, s->vol = vol, s->loop = loop;
    s->fade_in = s->rate / 4; /* (a quarter second in) */
    s->on = 1;
    return 1;
}

/* the next n samples (n <= SND_STREAM_CHUNK) into out; 0 once it has ended (not looping, or faded out) */
int sst_read(SndStream *s, s16 *out, int n) {
    if (!s->on || !mus_live(&s->d)) return 0;
    int got = 0;
    while (got < n) {
        int k = mus_read(&s->d, out + got, n - got);
        got += k;
        s->pos += k;
        if (got < n) { /* the end */
            if (!s->loop || (k == 0 && s->pos == 0)) break;
            mus_rewind(&s->d);
            s->pos = 0;
        }
    }
    for (int i = got; i < n; i++) out[i] = 0;
    /* the gain: volume x fade in x fade out (per sample, so the fades are smooth at any piece size) */
    for (int i = 0; i < n; i++) {
        f32 g = s->vol;
        if (s->fade_in > 0) g *= 1.0f - (f32)s->fade_in / (f32)(s->rate / 4), s->fade_in--;
        if (s->fade_len > 0) {
            if (s->fade_left <= 0) { out[i] = 0; continue; }
            g *= (f32)s->fade_left / (f32)s->fade_len;
            s->fade_left--;
        }
        f32 v = (f32)out[i] * g;
        out[i] = (s16)(v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v); /* (21-12: a volume over 1 clips, never wraps) */
    }
    if (s->fade_len > 0 && s->fade_left <= 0) s->on = 0; /* faded out: done */
    if (got == 0) s->on = 0;
    return got > 0 ? n : 0;
}

void sst_fade(SndStream *s, f32 secs) {
    if (!s->on || s->fade_len > 0) return;
    int n = (int)(secs * (f32)s->rate);
    LOG("stream: fading out at %.1f s of %.1f", (double)s->pos / s->rate, (double)s->n / s->rate);
    s->fade_left = s->fade_len = n > 0 ? n : 1;
}

void sst_close(SndStream *s) {
    mus_close(&s->d);
    s->on = 0;
}

#include "../platform/platform.h"

void snd_intro_start(const char *root) {
    if ((plat_getenv("BRW_SHOT") && !plat_getenv("BRW_AUDIO_FORCE")) || plat_getenv("BRW_MUTE")) return; /* (tests stay silent) */
    char path[512];
    snprintf(path, sizeof path, "%s/load/intro.bra", root);
    int ok = snd_stream_start(path, 0.8f, 1);
    LOG("intro song: %s", ok ? path : "none (load/intro.bra missing - tools/dev/intro_music.py)");
}
