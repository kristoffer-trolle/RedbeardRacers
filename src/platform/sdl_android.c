/* Android TV build: the SDL2 subset of android/SDL2/SDL.h. Audio devices are AAudio output streams (16-bit, the asked rate -
 * Android resamples); the stream's callback calls the SDL-style callback in pieces of spec.samples frames under the device's
 * lock, as SDL does. */
#include <SDL2/SDL.h>

#include <aaudio/AAudio.h>
#include <pthread.h>
#include <stdio.h>

#include "../core/base.h"

extern char g_android_files[512]; /* (platform_android.c: the app's files folder) */

#define MAX_DEV 4
typedef struct {
    int used, paused;
    SDL_AudioSpec spec;
    AAudioStream *st;
    pthread_mutex_t mx;
    volatile int lost; /* (the stream was disconnected: opened again from the main thread) */
} Dev;
static Dev g_dev[MAX_DEV];
static int g_suspended;
static char g_err[96] = "";

int SDL_InitSubSystem(Uint32 flags) { (void)flags; return 0; }
const char *SDL_GetError(void) { return g_err; }
void SDL_free(void *p) { free(p); }
char *SDL_GetBasePath(void) {
    size_t n = strlen(g_android_files);
    char *s = malloc(n + 2);
    if (!s) return NULL;
    memcpy(s, g_android_files, n);
    s[n] = '/', s[n + 1] = 0;
    return s;
}

static aaudio_data_callback_result_t data_cb(AAudioStream *st, void *ud, void *audio, int32_t frames) {
    (void)st;
    Dev *d = (Dev *)ud;
    int bpf = 2 * d->spec.channels;
    Uint8 *out = (Uint8 *)audio;
    if (d->paused || g_suspended) {
        memset(out, 0, (size_t)frames * bpf);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    pthread_mutex_lock(&d->mx);
    while (frames > 0) {
        int f = frames > d->spec.samples ? d->spec.samples : frames;
        d->spec.callback(d->spec.userdata, out, f * bpf);
        out += f * bpf;
        frames -= f;
    }
    pthread_mutex_unlock(&d->mx);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
static void error_cb(AAudioStream *st, void *ud, aaudio_result_t err) {
    (void)st, (void)err;
    ((Dev *)ud)->lost = 1;
}

static int dev_open(Dev *d) {
    AAudioStreamBuilder *b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return 0;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, d->spec.channels);
    AAudioStreamBuilder_setSampleRate(b, d->spec.freq);
    AAudioStreamBuilder_setDataCallback(b, data_cb, d);
    AAudioStreamBuilder_setErrorCallback(b, error_cb, d);
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &d->st);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) {
        snprintf(g_err, sizeof g_err, "AAudio: %s", AAudio_convertResultToText(r));
        d->st = NULL;
        return 0;
    }
    d->lost = 0;
    if (AAudioStream_getSampleRate(d->st) != d->spec.freq)
        LOG("audio: asked %d Hz, the stream has %d Hz", d->spec.freq, AAudioStream_getSampleRate(d->st));
    AAudioStream_requestStart(d->st);
    return 1;
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *want, SDL_AudioSpec *got, int allowed_changes) {
    (void)device, (void)iscapture, (void)allowed_changes;
    for (int i = 0; i < MAX_DEV; i++) {
        Dev *d = &g_dev[i];
        if (d->used) continue;
        memset(d, 0, sizeof *d);
        d->spec = *want;
        if (!d->spec.samples) d->spec.samples = 512;
        d->paused = 1; /* (SDL: a device starts paused) */
        pthread_mutex_init(&d->mx, NULL);
        if (!dev_open(d)) {
            pthread_mutex_destroy(&d->mx);
            return 0;
        }
        d->used = 1;
        if (got) *got = d->spec;
        return (SDL_AudioDeviceID)(i + 1);
    }
    snprintf(g_err, sizeof g_err, "no free audio device");
    return 0;
}

static Dev *dev_of(SDL_AudioDeviceID id) { return id >= 1 && id <= MAX_DEV && g_dev[id - 1].used ? &g_dev[id - 1] : NULL; }

void SDL_CloseAudioDevice(SDL_AudioDeviceID id) {
    Dev *d = dev_of(id);
    if (!d) return;
    if (d->st) {
        AAudioStream_requestStop(d->st);
        AAudioStream_close(d->st);
    }
    pthread_mutex_destroy(&d->mx);
    d->used = 0;
    d->st = NULL;
}
void SDL_PauseAudioDevice(SDL_AudioDeviceID id, int on) {
    Dev *d = dev_of(id);
    if (d) d->paused = on;
}
void SDL_LockAudioDevice(SDL_AudioDeviceID id) {
    Dev *d = dev_of(id);
    if (d) pthread_mutex_lock(&d->mx);
}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID id) {
    Dev *d = dev_of(id);
    if (d) pthread_mutex_unlock(&d->mx);
}

void android_audio_suspend(int on) {
    g_suspended = on;
    for (int i = 0; i < MAX_DEV; i++) {
        Dev *d = &g_dev[i];
        if (!d->used || !d->st) continue;
        if (on) AAudioStream_requestPause(d->st);
        else AAudioStream_requestStart(d->st);
    }
}
void android_audio_check(void) {
    for (int i = 0; i < MAX_DEV; i++) {
        Dev *d = &g_dev[i];
        if (!d->used || !d->lost) continue;
        LOG("audio: the output was lost - opening it again");
        if (d->st) AAudioStream_close(d->st);
        d->st = NULL;
        pthread_mutex_lock(&d->mx);
        dev_open(d);
        pthread_mutex_unlock(&d->mx);
        if (d->st && g_suspended) AAudioStream_requestPause(d->st);
    }
}
