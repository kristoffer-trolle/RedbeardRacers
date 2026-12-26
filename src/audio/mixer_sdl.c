/* PC: tiny software mixer on an SDL audio device (stereo s16, 22050 Hz). */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include "audio.h"

#define OUT_RATE 22050

typedef struct {
    const Sound *s;
    u64 pos;  /* 16.16 fixed point (64 bit: 32 bit wrapped after 3 s - long sounds looped their first seconds) */
    u32 step; /* 16.16 */
    s32 vl, vr; /* 0..256 */
    int loop, active;
    u16 gen;  /* play counter: handles = channel + counter (audio.h) */
} Chan;

static Chan g_ch[SND_CHANNELS];
static SDL_AudioDeviceID g_dev;
static FILE *g_wav; /* test: BRW_AUDIO_WAV=file.raw gets the mixed output instead of a device */
#define ON (g_dev || g_wav)
static void lock(void) { if (g_dev) SDL_LockAudioDevice(g_dev); }
static void unlock(void) { if (g_dev) SDL_UnlockAudioDevice(g_dev); }

/* 21-12: the music streams (audio.h) - mixed in here, a piece read and unpacked when the last one is used up */
typedef struct {
    MusDec d;
    s16 buf[SND_STREAM_CHUNK + 1];
    int nbuf, active;
    u64 pos; /* 16.16 in buf */
    u32 step;
    s32 vl, vr;
} Mus;
static Mus g_mus[SND_MUS];
static void mus_params(Mus *m, f32 vol, f32 pitch) {
    vol = CLAMP(vol, 0.0f, 8.0f);
    m->vl = m->vr = (s32)(vol * 256.0f);
    m->step = (u32)((f32)m->d.rate / OUT_RATE * CLAMP(pitch, 0.1f, 4.0f) * 65536.0f);
}
static int mus_fill(Mus *m) { /* (the last sample of the old piece kept in front: smooth across pieces) */
    s16 last = m->nbuf > 0 ? m->buf[m->nbuf] : 0;
    int k = mus_read(&m->d, m->buf + 1, SND_STREAM_CHUNK);
    m->buf[0] = last;
    m->nbuf = k;
    return k > 0;
}
static void SDLCALL mix(void *ud, Uint8 *stream, int len) {
    (void)ud;
    s16 *out = (s16 *)stream;
    int frames = len / 4;
    static s32 acc[2048 * 2];
    if (frames > 2048) frames = 2048;
    memset(acc, 0, sizeof(s32) * frames * 2);
    for (int c = 0; c < SND_CHANNELS; c++) {
        Chan *ch = &g_ch[c];
        if (!ch->active) continue;
        const s16 *d = ch->s->data;
        u32 n = ch->s->n;
        for (int i = 0; i < frames; i++) {
            u32 ip = (u32)(ch->pos >> 16);
            if (ip >= n) {
                if (!ch->loop) { ch->active = 0; break; }
                ch->pos -= (u64)n << 16;
                ip = (u32)(ch->pos >> 16);
            }
            s32 a = d[ip], b = d[ip + 1 < n ? ip + 1 : (ch->loop ? 0 : ip)];
            s32 v = a + (s32)(((s64)(b - a) * (s64)(ch->pos & 0xffff)) >> 16); /* (s64: the product overflows s32 on big jumps) */
            acc[i * 2] += (v * ch->vl) >> 8;
            acc[i * 2 + 1] += (v * ch->vr) >> 8;
            ch->pos += ch->step;
        }
    }
    for (int k = 0; k < SND_MUS; k++) {
        Mus *m = &g_mus[k];
        if (!m->active) continue;
        for (int i = 0; i < frames; i++) {
            u32 ip = (u32)(m->pos >> 16); /* (buf[1..nbuf] are this piece; buf[0] the sample before) */
            while (ip >= (u32)m->nbuf) {
                m->pos -= (u64)m->nbuf << 16;
                if (!mus_fill(m)) { m->active = 0; break; }
                ip = (u32)(m->pos >> 16);
            }
            if (!m->active) break;
            s32 a = m->buf[ip], b = m->buf[ip + 1];
            s32 v = a + (s32)(((s64)(b - a) * (s64)(m->pos & 0xffff)) >> 16);
            acc[i * 2] += (v * m->vl) >> 8;
            acc[i * 2 + 1] += (v * m->vr) >> 8;
            m->pos += m->step;
        }
        if (!m->active) mus_close(&m->d);
    }
    for (int i = 0; i < frames * 2; i++) { /* soft limiter: loud voices squash instead of cracking */
        s32 v = acc[i], av = v < 0 ? -v : v;
        if (av > 22000) av = 22000 + (s32)((f32)(av - 22000) / (1.0f + (f32)(av - 22000) / 10700.0f));
        out[i] = (s16)CLAMP(v < 0 ? -av : av, -32768, 32767);
    }
    for (int i = frames * 2; i < len / 2; i++) out[i] = 0;
}

int snd_init(void) {
    if (getenv("BRW_AUDIO_WAV")) {
        g_wav = fopen(getenv("BRW_AUDIO_WAV"), "wb");
        return g_wav != NULL;
    }
    if (getenv("BRW_SHOT") || getenv("BRW_MUTE")) return 0; /* tests stay silent */
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return 0;
    SDL_AudioSpec want = {0}, got;
    want.freq = OUT_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = mix;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    if (!g_dev) {
        LOG("audio: %s", SDL_GetError());
        return 0;
    }
    SDL_PauseAudioDevice(g_dev, 0);
    return 1;
}

static void set_params(Chan *ch, f32 vol, f32 pitch, f32 pan) {
    vol = CLAMP(vol, 0.0f, 8.0f); /* (voices: 3 x 1.3 since round 31, activists x2 since round 47 - the soft limiter catches peaks) */
    pan = CLAMP(pan, -1.0f, 1.0f);
    ch->vl = (s32)(vol * 256.0f * (pan > 0 ? 1.0f - pan : 1.0f));
    ch->vr = (s32)(vol * 256.0f * (pan < 0 ? 1.0f + pan : 1.0f));
    ch->step = (u32)((f32)ch->s->rate / OUT_RATE * CLAMP(pitch, 0.1f, 4.0f) * 65536.0f);
}

void snd_pause(int on) {
    if (g_dev) SDL_PauseAudioDevice(g_dev, on ? 1 : 0);
}

int snd_play(const Sound *s, f32 vol, f32 pitch, f32 pan, int loop) {
    if (snd_voice_muted(s)) return -1; /* (voices off: the title screen) */
    if (!ON || !s || !s->n) return -1;
    lock();
    int best = -1;
    for (int c = 0; c < SND_CHANNELS && best < 0; c++)
        if (!g_ch[c].active) best = c;
    static u16 gen[SND_CHANNELS];
    if (best >= 0) {
        Chan *ch = &g_ch[best];
        ch->gen = ++gen[best];
        ch->s = s;
        ch->pos = 0;
        ch->loop = loop;
        set_params(ch, vol, pitch, pan);
        ch->active = 1;
    }
    unlock();
    return best >= 0 ? SND_HANDLE(best, g_ch[best].gen) : -1;
}

static Chan *chan_of(int h) { /* the channel this handle started - NULL if the sound has ended or the channel moved on */
    if (h < 0) return NULL;
    Chan *ch = &g_ch[SND_CH(h)];
    return ch->active && SND_HANDLE(SND_CH(h), ch->gen) == h ? ch : NULL;
}

void snd_set(int h, f32 vol, f32 pitch, f32 pan) {
    if (!ON) return;
    lock();
    Chan *ch = chan_of(h);
    if (ch) set_params(ch, vol, pitch, pan);
    unlock();
}

void snd_stop(int h) {
    if (!ON) return;
    lock();
    Chan *ch = chan_of(h);
    if (ch) ch->active = 0;
    unlock();
}

int snd_playing(int h) { return ON && chan_of(h) != NULL; }

void snd_pump(f32 dt) { /* test: mix dt seconds into the raw file (stereo s16 22050 Hz) */
    if (!g_wav) return;
    static Uint8 buf[2048 * 4];
    static f32 carry;
    carry += dt * OUT_RATE;
    int frames = (int)carry;
    carry -= frames;
    while (frames > 0) {
        int f = frames > 2048 ? 2048 : frames;
        mix(NULL, buf, f * 4);
        fwrite(buf, 4, (size_t)f, g_wav);
        frames -= f;
    }
}

/* ---- the stream (stream.c): its own SDL device, mono at the file's rate (SDL converts); the callback reads the pieces ---- */
static SDL_AudioDeviceID g_sdev;
static SndStream g_st;
static void SDLCALL stream_cb(void *ud, Uint8 *b, int len) {
    (void)ud;
    if (!sst_read(&g_st, (s16 *)b, len / 2)) memset(b, 0, (size_t)len);
}
int snd_stream_start(const char *path, f32 vol, int loop) {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return 0;
    if (g_sdev) {
        SDL_CloseAudioDevice(g_sdev);
        g_sdev = 0;
    }
    sst_close(&g_st);
    if (!sst_open(&g_st, path, vol, loop)) return 0;
    SDL_AudioSpec want = {0}, got;
    want.freq = g_st.rate;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = stream_cb;
    g_sdev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    if (!g_sdev) {
        sst_close(&g_st);
        return 0;
    }
    SDL_PauseAudioDevice(g_sdev, 0);
    return 1;
}
void snd_stream_stop(f32 fade_secs) {
    if (!g_sdev) return;
    SDL_LockAudioDevice(g_sdev);
    sst_fade(&g_st, fade_secs);
    SDL_UnlockAudioDevice(g_sdev);
}

/* ---- 21-12: the music streams ---- */
int snd_mus_play(int slot, const char *path, f32 vol, f32 pitch, f32 start_s, f32 len_s) {
    if (!ON || slot < 0 || slot >= SND_MUS) return 0;
    MusDec d;
    if (!mus_open(&d, path, start_s, len_s)) return 0;
    lock();
    Mus *m = &g_mus[slot];
    mus_close(&m->d);
    m->d = d;
    m->nbuf = 0;
    m->buf[0] = 0;
    m->pos = 0;
    mus_params(m, vol, pitch);
    m->active = mus_fill(m);
    m->buf[0] = m->buf[1];
    m->pos = 1u << 16;
    if (!m->active) mus_close(&m->d);
    unlock();
    return m->active;
}
void snd_mus_set(int slot, f32 vol, f32 pitch) {
    if (!ON || slot < 0 || slot >= SND_MUS) return;
    lock();
    if (g_mus[slot].active) mus_params(&g_mus[slot], vol, pitch);
    unlock();
}
void snd_mus_stop(int slot) {
    if (!ON || slot < 0 || slot >= SND_MUS) return;
    lock();
    g_mus[slot].active = 0;
    mus_close(&g_mus[slot].d);
    unlock();
}
int snd_mus_playing(int slot) { return ON && slot >= 0 && slot < SND_MUS && g_mus[slot].active; }
