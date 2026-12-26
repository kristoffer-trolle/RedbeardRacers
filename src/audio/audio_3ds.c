/* 3DS: the DSP (ndsp) plays our 16-bit mono samples straight from the linear heap (round 41). 16 of its 24 channels.
 * Volumes above 1 work here (the mix is float) - the Wii's ASND stops at 1. Needs the DSP firmware (sdmc:/3ds/dspfirm.cdc,
 * dumped on the console - emulators have their own); without it the game is silent. */
#include <3ds.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "audio.h"

static int g_on, g_paused;
static const Sound *g_snd[SND_CHANNELS];
static ndspWaveBuf g_wb[SND_CHANNELS];
static u16 g_gen[SND_CHANNELS];

/* 21-12: quitting (Start -> Y) crashed a real 3DS (Luma dump: data abort in libctru's DSP thread, ndspiReadChnState):
 * exit() frees the heap while the DSP thread and our two refill threads still run on their freed stacks. So at exit
 * the refill threads stop and are waited for, then ndspExit() as many times as we called ndspInit (atexit: every
 * way out - plat_shutdown, the language menu's exit(0) - goes through it). */
static volatile int g_quit;
static int g_ninit; /* (our ndspInit calls still open) */
static void snd_exit(void);
static int ndsp_open(void) {
    static int reg;
    if (!reg) reg = 1, atexit(snd_exit);
    if (R_FAILED(ndspInit())) return 0;
    g_ninit++;
    return 1;
}
static void ndsp_close(void) {
    if (g_ninit > 0) g_ninit--, ndspExit();
}

static int chan_of(int h) {
    if (h < 0) return -1;
    int c = SND_CH(h);
    return g_snd[c] && SND_HANDLE(c, g_gen[c]) == h ? c : -1;
}

int snd_init(void) {
    if ((plat_getenv("BRW_SHOT") && !plat_getenv("BRW_AUDIO_FORCE")) || plat_getenv("BRW_MUTE")) return 0;
    if (!ndsp_open()) {
        LOG("audio: no DSP firmware - silent");
        return 0;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    g_on = 1;
    return 1;
}

static void mix(int c, f32 vol, f32 pan) {
    float m[12];
    memset(m, 0, sizeof m);
    vol = CLAMP(vol, 0.0f, 8.0f); /* (round 47: activists / big figs x2) */
    pan = CLAMP(pan, -1.0f, 1.0f);
    m[0] = vol * (pan > 0 ? 1.0f - pan : 1.0f);
    m[1] = vol * (pan < 0 ? 1.0f + pan : 1.0f);
    ndspChnSetMix(c, m);
}

/* round 68: busy = our wave buffer is queued or playing. ndspChnIsPlaying() says "playing" a little late, so a channel
 * started this frame looked free and the next sound in the same frame took it (a shot + its hit: only the hit was heard) */
static int busy(int c) { return g_snd[c] && (g_wb[c].status == NDSP_WBUF_QUEUED || g_wb[c].status == NDSP_WBUF_PLAYING); }

int snd_play(const Sound *s, f32 vol, f32 pitch, f32 pan, int loop) {
    if (snd_voice_muted(s)) return -1; /* (voices off: the title screen) */
    if (!g_on || !s || !s->n) return -1;
    int c = -1;
    for (int i = 0; i < SND_CHANNELS && c < 0; i++)
        if (!busy(i)) c = i;
    if (c < 0) return -1;
    ndspChnWaveBufClear(c);
    ndspChnReset(c);
    ndspChnSetInterp(c, NDSP_INTERP_LINEAR);
    ndspChnSetFormat(c, NDSP_FORMAT_MONO_PCM16);
    ndspChnSetRate(c, (f32)s->rate * CLAMP(pitch, 0.1f, 4.0f));
    mix(c, vol, pan);
    memset(&g_wb[c], 0, sizeof g_wb[c]);
    g_wb[c].data_vaddr = s->data;
    g_wb[c].nsamples = s->n;
    g_wb[c].looping = loop != 0;
    DSP_FlushDataCache(s->data, s->n * 2);
    ndspChnWaveBufAdd(c, &g_wb[c]);
    ndspChnSetPaused(c, g_paused);
    g_snd[c] = s;
    return SND_HANDLE(c, ++g_gen[c]);
}

void snd_set(int h, f32 vol, f32 pitch, f32 pan) {
    int c = g_on ? chan_of(h) : -1;
    if (c < 0) return;
    mix(c, vol, pan);
    ndspChnSetRate(c, (f32)g_snd[c]->rate * CLAMP(pitch, 0.1f, 4.0f));
}

void snd_stop(int h) {
    int c = g_on ? chan_of(h) : -1;
    if (c < 0) return;
    ndspChnWaveBufClear(c);
    g_snd[c] = NULL;
}

void snd_pump(f32 dt) { (void)dt; }

void snd_pause(int on) {
    if (!g_on) return;
    g_paused = on;
    for (int c = 0; c < SND_CHANNELS; c++) ndspChnSetPaused(c, on != 0);
    for (int c = 0; c < SND_MUS; c++) ndspChnSetPaused(21 + c, on != 0); /* (the music streams) */
}

int snd_playing(int h) {
    int c = g_on ? chan_of(h) : -1;
    return c >= 0 && busy(c);
}

/* ---- the stream (stream.c): DSP channel 23 (the sounds use 0..15), 3 pieces queued in turn, a thread on the system core
 * refills them from the file as they finish. Its own ndspInit (counted by libctru): it plays before snd_init too. ---- */
#define ST_CH 23
#define ST_BUFS 3
static SndStream g_st;
static ndspWaveBuf g_swb[ST_BUFS];
static s16 *g_sbuf;
static volatile int g_srun, g_sstop;
static volatile f32 g_sfade;
static Thread g_sth;
static int st_fill(int k) {
    if (!sst_read(&g_st, g_sbuf + k * SND_STREAM_CHUNK, SND_STREAM_CHUNK)) return 0;
    DSP_FlushDataCache(g_sbuf + k * SND_STREAM_CHUNK, SND_STREAM_CHUNK * 2);
    memset(&g_swb[k], 0, sizeof g_swb[k]);
    g_swb[k].data_vaddr = g_sbuf + k * SND_STREAM_CHUNK;
    g_swb[k].nsamples = SND_STREAM_CHUNK;
    ndspChnWaveBufAdd(ST_CH, &g_swb[k]);
    return 1;
}
static void st_thread(void *arg) {
    (void)arg;
    int live = 1;
    while (live && !g_quit) {
        if (g_sstop) sst_fade(&g_st, g_sfade), g_sstop = 0;
        for (int k = 0; k < ST_BUFS && live; k++)
            if (g_swb[k].status == NDSP_WBUF_DONE) live = st_fill(k);
        svcSleepThread(20000000LL);
    }
    while (ndspChnIsPlaying(ST_CH) && !g_sstop && !g_quit) svcSleepThread(20000000LL); /* (the last pieces play out) */
    ndspChnWaveBufClear(ST_CH);
    sst_close(&g_st);
    ndsp_close();
    g_srun = 0;
    if (!g_quit) LOG("stream: ended");
}

int snd_stream_start(const char *path, f32 vol, int loop) {
    if (g_srun) return 0; /* (one at a time) */
    if (!g_sbuf) g_sbuf = (s16 *)linearAlloc(ST_BUFS * SND_STREAM_CHUNK * 2); /* (24 KB, kept) */
    if (g_quit || !g_sbuf || !ndsp_open()) return 0;
    if (!sst_open(&g_st, path, vol, loop)) {
        ndsp_close();
        return 0;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(ST_CH);
    ndspChnSetInterp(ST_CH, NDSP_INTERP_LINEAR);
    ndspChnSetFormat(ST_CH, NDSP_FORMAT_MONO_PCM16);
    ndspChnSetRate(ST_CH, (f32)g_st.rate);
    float m[12] = {1, 1};
    ndspChnSetMix(ST_CH, m);
    for (int k = 0; k < ST_BUFS; k++) st_fill(k);
    g_sstop = 0;
    g_srun = 1;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    g_sth = threadCreate(st_thread, NULL, 8 * 1024, prio - 1, -2, true);
    if (!g_sth) {
        ndspChnWaveBufClear(ST_CH);
        sst_close(&g_st);
        ndsp_close();
        g_srun = 0;
        return 0;
    }
    return 1;
}
void snd_stream_stop(f32 fade_secs) {
    LOG("stream: stop (running %d, at %.1f s)", g_srun, (double)g_st.pos / (g_st.rate ? g_st.rate : 1));
    if (!g_srun) return;
    g_sfade = fade_secs;
    g_sstop = 1;
}

/* ---- 21-12: the music streams (audio.h): DSP channels 21-22, 3 pieces each queued in turn; one thread refills them all ---- */
#define MUS_CH0 21
#define MUS_BUFS 3
typedef struct {
    MusDec d;
    ndspWaveBuf wb[MUS_BUFS];
    s16 *buf;
    volatile int active, ended;
    u32 rate;
} Mus;
static Mus g_mus[SND_MUS];
static LightLock g_mlock;
static Thread g_mth;
static int mus_fill(Mus *m, int c, int k) { /* (locked) */
    s16 *b = m->buf + k * SND_STREAM_CHUNK;
    int got = m->ended ? 0 : mus_read(&m->d, b, SND_STREAM_CHUNK);
    if (got <= 0) { m->ended = 1; return 0; }
    DSP_FlushDataCache(b, (u32)got * 2);
    memset(&m->wb[k], 0, sizeof m->wb[k]);
    m->wb[k].data_vaddr = b;
    m->wb[k].nsamples = (u32)got;
    ndspChnWaveBufAdd(c, &m->wb[k]);
    return 1;
}
static void mus_thread(void *arg) {
    (void)arg;
    while (!g_quit) {
        LightLock_Lock(&g_mlock);
        for (int s = 0; s < SND_MUS; s++) {
            Mus *m = &g_mus[s];
            if (!m->active) continue;
            int queued = 0;
            for (int k = 0; k < MUS_BUFS; k++) {
                if (m->wb[k].status == NDSP_WBUF_DONE && !m->ended) mus_fill(m, MUS_CH0 + s, k);
                if (m->wb[k].status == NDSP_WBUF_QUEUED || m->wb[k].status == NDSP_WBUF_PLAYING) queued = 1;
            }
            if (m->ended && !queued) m->active = 0, mus_close(&m->d);
        }
        LightLock_Unlock(&g_mlock);
        svcSleepThread(15000000LL);
    }
}
static void mus_mix(int c, f32 vol) {
    float mx[12];
    memset(mx, 0, sizeof mx);
    mx[0] = mx[1] = CLAMP(vol, 0.0f, 8.0f);
    ndspChnSetMix(c, mx);
}
int snd_mus_play(int slot, const char *path, f32 vol, f32 pitch, f32 start_s, f32 len_s) {
    if (!g_on || slot < 0 || slot >= SND_MUS) return 0;
    Mus *m = &g_mus[slot];
    int c = MUS_CH0 + slot;
    if (!g_mth) {
        LightLock_Init(&g_mlock);
        for (int k = 0; k < SND_MUS; k++) g_mus[k].buf = (s16 *)linearAlloc(MUS_BUFS * SND_STREAM_CHUNK * 2); /* (24 KB each, kept) */
        s32 prio = 0x30;
        svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
        g_mth = threadCreate(mus_thread, NULL, 8 * 1024, prio - 1, -2, false); /* (joined at exit) */
        if (!g_mth) return 0;
    }
    if (!m->buf) return 0;
    MusDec d;
    if (!mus_open(&d, path, start_s, len_s)) return 0;
    LightLock_Lock(&g_mlock);
    ndspChnWaveBufClear(c);
    mus_close(&m->d);
    m->d = d;
    m->rate = d.rate;
    m->ended = 0;
    memset(m->wb, 0, sizeof m->wb);
    ndspChnReset(c);
    ndspChnSetInterp(c, NDSP_INTERP_LINEAR);
    ndspChnSetFormat(c, NDSP_FORMAT_MONO_PCM16);
    ndspChnSetRate(c, (f32)m->rate * CLAMP(pitch, 0.1f, 4.0f));
    mus_mix(c, vol);
    int ok = 0;
    for (int k = 0; k < MUS_BUFS; k++) ok |= mus_fill(m, c, k);
    ndspChnSetPaused(c, g_paused);
    m->active = ok;
    if (!ok) mus_close(&m->d);
    LightLock_Unlock(&g_mlock);
    return ok;
}
void snd_mus_set(int slot, f32 vol, f32 pitch) {
    if (!g_on || slot < 0 || slot >= SND_MUS || !g_mus[slot].active) return;
    mus_mix(MUS_CH0 + slot, vol);
    ndspChnSetRate(MUS_CH0 + slot, (f32)g_mus[slot].rate * CLAMP(pitch, 0.1f, 4.0f));
}
void snd_mus_stop(int slot) {
    if (!g_on || slot < 0 || slot >= SND_MUS || !g_mth) return;
    LightLock_Lock(&g_mlock);
    ndspChnWaveBufClear(MUS_CH0 + slot);
    g_mus[slot].active = 0;
    mus_close(&g_mus[slot].d);
    LightLock_Unlock(&g_mlock);
}
int snd_mus_playing(int slot) { return g_on && slot >= 0 && slot < SND_MUS && g_mus[slot].active; }

static void snd_exit(void) {
    g_quit = 1;
    for (int i = 0; i < 100 && g_srun; i++) svcSleepThread(10000000LL); /* (the stream thread ends by itself, at most 1 s) */
    if (g_mth && threadJoin(g_mth, 1000000000ULL) == 0) threadFree(g_mth);
    g_mth = NULL;
    if (g_on)
        for (int c = 0; c < 24; c++) ndspChnWaveBufClear(c);
    g_on = 0;
    while (g_ninit > 0) ndsp_close(); /* (the DSP thread stops before the heap goes) */
}
