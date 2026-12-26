/* Wii: ASND voices play our big-endian 16-bit mono samples straight from MEM2. */
#include <asndlib.h>
#include <gccore.h>
#include <string.h>
#include <unistd.h>
#include <ogc/mutex.h>

#include "../platform/platform.h"
#include "audio.h"

static int g_on;
static const Sound *g_snd[SND_CHANNELS];
static int g_loop[SND_CHANNELS];
static u16 g_gen[SND_CHANNELS]; /* play counter per voice: handles = voice + counter (audio.h) */

static int voice_of(int h) { /* the voice this handle started, or -1 */
    if (h < 0) return -1;
    int c = SND_CH(h);
    return g_snd[c] && SND_HANDLE(c, g_gen[c]) == h ? c : -1;
}

static int g_asnd;
static void asnd_up(void) { /* (once: the stream may have started it before snd_init) */
    if (g_asnd) return;
    ASND_Init();
    ASND_Pause(0);
    g_asnd = 1;
}

int snd_init(void) {
    if ((plat_getenv("BRW_SHOT") && !plat_getenv("BRW_AUDIO_FORCE")) || plat_getenv("BRW_MUTE")) return 0; /* tests stay silent */
    asnd_up();
    g_on = 1;
    return 1;
}

static void vols(f32 vol, f32 pan, int *l, int *r) {
    vol = CLAMP(vol, 0.0f, 1.0f);
    pan = CLAMP(pan, -1.0f, 1.0f);
    *l = (int)(vol * 255.0f * (pan > 0 ? 1.0f - pan : 1.0f));
    *r = (int)(vol * 255.0f * (pan < 0 ? 1.0f + pan : 1.0f));
}

int snd_play(const Sound *s, f32 vol, f32 pitch, f32 pan, int loop) {
    if (snd_voice_muted(s)) return -1; /* (voices off: the title screen) */
    if (!g_on || !s || !s->n) return -1;
    int v = ASND_GetFirstUnusedVoice();
    if (v < 0 || v >= SND_CHANNELS) return -1;
    int l, r;
    vols(vol, pan, &l, &r);
    int hz = (int)((f32)s->rate * CLAMP(pitch, 0.1f, 4.0f));
    int bytes = (int)((s->n * 2 + 31) & ~31u);
    DCFlushRange((void *)s->data, bytes);
    if (loop && s->n * 2 >= 64) bytes = (int)((s->n * 2) & ~31u); /* round 68: a loop rounded UP played up to 15 samples of padding
                                                                    * silence every time round (a click) - round down instead */
    if (loop)
        ASND_SetInfiniteVoice(v, VOICE_MONO_16BIT, hz, 0, (void *)s->data, bytes, l, r);
    else
        ASND_SetVoice(v, VOICE_MONO_16BIT, hz, 0, (void *)s->data, bytes, l, r, NULL);
    g_snd[v] = s;
    g_loop[v] = loop;
    return SND_HANDLE(v, ++g_gen[v]);
}

void snd_set(int h, f32 vol, f32 pitch, f32 pan) {
    int c = g_on ? voice_of(h) : -1;
    if (c < 0) return;
    int l, r;
    vols(vol, pan, &l, &r);
    ASND_ChangeVolumeVoice(c, l, r);
    ASND_ChangePitchVoice(c, (int)((f32)g_snd[c]->rate * CLAMP(pitch, 0.1f, 4.0f)));
}

void snd_stop(int h) {
    int c = g_on ? voice_of(h) : -1;
    if (c < 0) return;
    ASND_StopVoice(c);
    g_snd[c] = NULL;
}

void snd_pump(f32 dt) { (void)dt; }

void snd_pause(int on) {
    if (g_on) ASND_Pause(on ? 1 : 0);
}

int snd_playing(int h) {
    int c = g_on ? voice_of(h) : -1;
    return c >= 0 && ASND_StatusVoice(c) == SND_WORKING;
}

/* ---- the stream (stream.c): one ASND voice fed piece by piece (its second-buffer slot), a thread refills from the file ---- */
#define ST_BUFS 3
static SndStream g_st;
static s16 g_sbuf[ST_BUFS][SND_STREAM_CHUNK] __attribute__((aligned(32)));
static volatile int g_srun, g_sstop;
static volatile f32 g_sfade;
static s32 g_svoice = -1;
static lwp_t g_sth = LWP_THREAD_NULL;
static int st_read(int k) {
    if (!sst_read(&g_st, g_sbuf[k], SND_STREAM_CHUNK)) return 0;
    DCFlushRange(g_sbuf[k], sizeof g_sbuf[k]);
    return 1;
}
static void *st_thread(void *arg) {
    (void)arg;
    int k = 2, live = 1;
    while (live) {
        if (g_sstop) sst_fade(&g_st, g_sfade), g_sstop = 0;
        if (ASND_TestVoiceBufferReady(g_svoice) == 1) {
            if ((live = st_read(k))) ASND_AddVoice(g_svoice, g_sbuf[k], sizeof g_sbuf[k]);
            k = (k + 1) % ST_BUFS;
        }
        if (ASND_StatusVoice(g_svoice) != SND_WORKING) break;
        usleep(10000);
    }
    while (live == 0 && ASND_StatusVoice(g_svoice) == SND_WORKING && !g_sstop) usleep(20000); /* (the last pieces play out) */
    ASND_StopVoice(g_svoice);
    sst_close(&g_st);
    g_srun = 0;
    return NULL;
}
int snd_stream_start(const char *path, f32 vol, int loop) {
    if (g_srun) return 0;
    if (!sst_open(&g_st, path, vol, loop)) return 0;
    asnd_up();
    g_svoice = ASND_GetFirstUnusedVoice();
    if (g_svoice < 0 || !st_read(0) || !st_read(1)) {
        sst_close(&g_st);
        return 0;
    }
    ASND_SetVoice(g_svoice, VOICE_MONO_16BIT, g_st.rate, 0, g_sbuf[0], sizeof g_sbuf[0], 255, 255, NULL);
    ASND_AddVoice(g_svoice, g_sbuf[1], sizeof g_sbuf[1]);
    g_sstop = 0;
    g_srun = 1;
    if (LWP_CreateThread(&g_sth, st_thread, NULL, NULL, 16 * 1024, 70) < 0) {
        ASND_StopVoice(g_svoice);
        sst_close(&g_st);
        g_srun = 0;
        return 0;
    }
    return 1;
}
void snd_stream_stop(f32 fade_secs) {
    if (!g_srun) return;
    g_sfade = fade_secs;
    g_sstop = 1;
}

/* ---- 21-12: the music streams (audio.h): an ASND voice each, fed piece by piece; one thread refills them all ---- */
#define MUS_BUFS 3
typedef struct {
    MusDec d;
    s16 buf[MUS_BUFS][SND_STREAM_CHUNK] __attribute__((aligned(32)));
    int next;
    s32 voice;
    volatile int active, ended;
    u32 rate;
} Mus;
static Mus g_mus[SND_MUS];
static mutex_t g_mlock = LWP_MUTEX_NULL;
static lwp_t g_mth = LWP_THREAD_NULL;
static int mus_read_buf(Mus *m, int k) { /* (locked) the piece, padded with silence at the end */
    int got = m->ended ? 0 : mus_read(&m->d, m->buf[k], SND_STREAM_CHUNK);
    if (got <= 0) { m->ended = 1; return 0; }
    if (got < SND_STREAM_CHUNK) memset(m->buf[k] + got, 0, (size_t)(SND_STREAM_CHUNK - got) * 2), m->ended = 1;
    DCFlushRange(m->buf[k], sizeof m->buf[k]);
    return 1;
}
static void *mus_thread(void *arg) {
    (void)arg;
    for (;;) {
        LWP_MutexLock(g_mlock);
        for (int s = 0; s < SND_MUS; s++) {
            Mus *m = &g_mus[s];
            if (!m->active) continue;
            if (!m->ended && ASND_TestVoiceBufferReady(m->voice) == 1 && mus_read_buf(m, m->next)) {
                ASND_AddVoice(m->voice, m->buf[m->next], sizeof m->buf[0]);
                m->next = (m->next + 1) % MUS_BUFS;
            }
            if (ASND_StatusVoice(m->voice) != SND_WORKING) m->active = 0, mus_close(&m->d), ASND_StopVoice(m->voice);
        }
        LWP_MutexUnlock(g_mlock);
        usleep(10000);
    }
    return NULL;
}
int snd_mus_play(int slot, const char *path, f32 vol, f32 pitch, f32 start_s, f32 len_s) {
    if (!g_on || slot < 0 || slot >= SND_MUS) return 0;
    if (g_mth == LWP_THREAD_NULL) {
        LWP_MutexInit(&g_mlock, false);
        if (LWP_CreateThread(&g_mth, mus_thread, NULL, NULL, 16 * 1024, 70) < 0) return 0;
    }
    MusDec d;
    if (!mus_open(&d, path, start_s, len_s)) return 0;
    LWP_MutexLock(g_mlock);
    Mus *m = &g_mus[slot];
    if (m->active) ASND_StopVoice(m->voice);
    mus_close(&m->d);
    m->d = d;
    m->rate = d.rate;
    m->ended = 0;
    m->active = 0;
    int ok = 0;
    m->voice = ASND_GetFirstUnusedVoice();
    if (m->voice >= 0 && mus_read_buf(m, 0)) {
        int l, r;
        vols(vol, 0, &l, &r);
        ASND_SetVoice(m->voice, VOICE_MONO_16BIT, (int)((f32)m->rate * CLAMP(pitch, 0.1f, 4.0f)), 0, m->buf[0], sizeof m->buf[0], l, r, NULL);
        if (mus_read_buf(m, 1)) ASND_AddVoice(m->voice, m->buf[1], sizeof m->buf[1]);
        m->next = 2;
        ok = m->active = 1;
    }
    if (!ok) mus_close(&m->d);
    LWP_MutexUnlock(g_mlock);
    return ok;
}
void snd_mus_set(int slot, f32 vol, f32 pitch) {
    if (!g_on || slot < 0 || slot >= SND_MUS || !g_mus[slot].active) return;
    int l, r;
    vols(vol, 0, &l, &r);
    ASND_ChangeVolumeVoice(g_mus[slot].voice, l, r);
    ASND_ChangePitchVoice(g_mus[slot].voice, (int)((f32)g_mus[slot].rate * CLAMP(pitch, 0.1f, 4.0f)));
}
void snd_mus_stop(int slot) {
    if (!g_on || slot < 0 || slot >= SND_MUS || g_mth == LWP_THREAD_NULL) return;
    LWP_MutexLock(g_mlock);
    if (g_mus[slot].active) ASND_StopVoice(g_mus[slot].voice);
    g_mus[slot].active = 0;
    mus_close(&g_mus[slot].d);
    LWP_MutexUnlock(g_mlock);
}
int snd_mus_playing(int slot) { return g_on && slot >= 0 && slot < SND_MUS && g_mus[slot].active; }
