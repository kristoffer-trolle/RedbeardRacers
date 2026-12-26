/* Android TV build: the few SDL2 calls the shared PC code makes (mixer_sdl.c: audio devices; lang.c / save.c:
 * SDL_GetBasePath), implemented in sdl_android.c on AAudio. Not SDL - only these names. */
#ifndef BRW_SDL_SHIM_H
#define BRW_SDL_SHIM_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int16_t Sint16;
#define SDLCALL

#define SDL_INIT_AUDIO 0x10u
#define AUDIO_S16SYS 0x8010
typedef Uint32 SDL_AudioDeviceID;
typedef Uint16 SDL_AudioFormat;
typedef void (SDLCALL *SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);
typedef struct {
    int freq;
    SDL_AudioFormat format;
    Uint8 channels, silence;
    Uint16 samples, padding;
    Uint32 size;
    SDL_AudioCallback callback;
    void *userdata;
} SDL_AudioSpec;

int SDL_InitSubSystem(Uint32 flags);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *want, SDL_AudioSpec *got, int allowed_changes);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on);
void SDL_LockAudioDevice(SDL_AudioDeviceID dev);
void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev);
const char *SDL_GetError(void);
char *SDL_GetBasePath(void); /* the app's files folder with a '/' at the end (malloc'ed: SDL_free) */
void SDL_free(void *p);

/* (platform_android.c) the app went to the background / came back: every device holds / plays on; a device that lost its
 * output (the TV's audio route changed) is opened again */
void android_audio_suspend(int on);
void android_audio_check(void);
#endif
