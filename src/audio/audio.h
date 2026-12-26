/* Sound effects: 16-bit mono PCM (.bra, ripped from LEGO Racers' ADPCM), a handful of
 * channels with volume / pitch / pan. PC: own software mixer on an SDL audio device.
 * Wii: ASND hardware voices. Automated test runs (BRW_SHOT) stay silent. */
#ifndef BRW_AUDIO_H
#define BRW_AUDIO_H

#include "../core/arena.h"
#include <stdio.h>
#include "../core/base.h"

typedef struct {
    const s16 *data; /* 32-byte aligned, target endian */
    u32 n;           /* samples */
    u32 rate;        /* Hz */
} Sound;

#define SND_CHANNELS 16
#define SND_CH(h) ((h) & 15)                  /* handle -> channel */
#define SND_HANDLE(ch, gen) ((ch) | (int)(((gen) & 0xffffu) << 4))

int snd_init(void); /* 0 = no audio (test run / no device): every call below is then a no-op */
Sound *snd_load(Arena *a, const char *root, const char *rel); /* NULL if missing */
/* 21-12, three languages: what is spoken or sung has the language before the extension - "voices_tts/pir_n0_en.bra". snd_load (for a
 * path with "voice" in it), vb_set and snd_lang_path take that file when it is there, else the one without (lang.c sets the code). */
extern char g_snd_lang[4];
const char *snd_lang_path(char *out, int n, const char *rel); /* rel with "_<code>" before the extension (out) */
int snd_there_lang(const char *path); /* 21-12: only the chosen language's file (counting clips: no stale ones) */
/* opens a sound file to read in pieces (music/, radio/: songs are sung in every language - "music/party_0_en.bra"): the chosen language's
 * file when there is one, else the path itself. Every reader of music/ and radio/ goes through this (the code names the plain file). */
FILE *snd_fopen(const char *path, u32 *base, u32 *size); /* (base, size: as arena_fopen) */
/* 18-12: voices can be switched off (the title screen: no NPC talk, no Redbeard "ARRR"). A voice = a sound snd_load read from a
 * path with "voice" in it (gamedata/voices/, voices_tts/) or a voice bank line; snd_play refuses those (-1) while they are off. */
void snd_voices(int on);
void snd_mark_voice(const Sound *s);
int snd_voice_muted(const Sound *s); /* (the backends' snd_play asks) */
/* snd_load leaves at least this much of the arena free (NULL instead): the sounds are loaded before the world is built,
 * which needs ~15 MB - on the 3DS (a ~20 MB arena) not every sound fits. 0 = no limit. */
extern size_t snd_keep;
#define BRA_BBYTES 596 /* a packed "BRA2" block: 1024 samples (sound_load.c, stream.c) */
/* round 75: packed sounds ("BRA2", tools/bra_adpcm.c). A file of fsize bytes needs bra_room() bytes; read it to
 * buf + bra_tail(room, fsize) and bra_unpack turns the buffer into a plain "BRA1" image (16-bit) at buf. 1 = ok */
u32 bra_room(u32 fsize);
/* 22-12, PC only: "BRA3" = the same 32-byte header (rate, n) + an Ogg Vorbis stream (tools/pc_vorbis.py; vorbis.c). The consoles'
 * data never has it, and they do not build the decoder (BRW_VORBIS 0: bra_unpack refuses BRA3, snd_room never reads a header). */
#if !defined(GEKKO) && !defined(__3DS__)
#define BRW_VORBIS 1
void *vorb_open_file(FILE *f, u32 len); /* the stream from f's position, len bytes; NULL = not Vorbis */
int vorb_read(void *v, s16 *out, int n);
int vorb_seek(void *v, u32 sample);
void vorb_close(void *v);
int vorb_decode(const u8 *ogg, u32 len, s16 *out, u32 n);
#else
#define BRW_VORBIS 0
#endif
/* the block a sound needs (as bra_room) - for a BRA3 file read from its header (main: from the main thread). 0 = unreadable */
u32 snd_room(const char *path, u32 fsize, int main);
u32 bra_tail(u32 room, u32 fsize);
int bra_unpack(u8 *buf, u32 room, u32 fsize);

/* returns a handle (the channel + a play counter), or -1. A handle only reaches the sound it started: once that
 * has ended and another sound took the channel, snd_set/stop/playing on the old handle do nothing.
 * pitch 1 = original speed; pan -1 left .. 1 right */
int snd_play(const Sound *s, f32 vol, f32 pitch, f32 pan, int loop);
void snd_set(int ch, f32 vol, f32 pitch, f32 pan);
void snd_stop(int ch);
void snd_pause(int on); /* everything holds (the pause screen) */
int snd_playing(int ch);
void snd_pump(f32 dt); /* test only (BRW_AUDIO_WAV): mixes offline into a file */

/* ---- streamed songs (stream.c + each backend): read from their file a piece at a time, never whole (16-12) ---- */
#define SND_STREAM_CHUNK 4096 /* samples per piece */
typedef struct {
    u32 base; /* (where the file starts in f: it may lie in a pack) */
    FILE *f;
    int packed;
    u32 rate, n, pos, end;  /* samples: in the file, read so far, where to stop */
    s16 blk[1024];          /* (packed: the block unpacked) */
    u32 blk_n, blk_at;
    void *vorb;             /* (PC, BRA3: the Vorbis decoder) */
} MusDec;
typedef struct {
    MusDec d;          /* the file (a .bra like the songs) */
    long n, pos;       /* samples in the file, where we are */
    int rate, loop, on;
    f32 vol;
    int fade_in, fade_len, fade_left; /* samples left of the fade-in; fade-out length / samples left (0 = none) */
} SndStream;
int sst_open(SndStream *s, const char *path, f32 vol, int loop); /* shared: open the file, its rate from the header (0: missing / too short) */
int sst_read(SndStream *s, s16 *out, int n); /* shared: the next n samples, gain + fades applied (0: it has ended) */
void sst_fade(SndStream *s, f32 secs);       /* shared: fade out, then it ends */
void sst_close(SndStream *s);
/* the backend's one stream (the loading screen's song; later the music and the radio): works before snd_init too */
int snd_stream_start(const char *path, f32 vol, int loop);
void snd_stream_stop(f32 fade_secs); /* fades out and ends by itself (does not wait) */
/* ---- 21-12 ("a streaming code we reuse for music, radio ..."): music streams. A song / radio piece (.bra, packed or
 * not) is read and unpacked a piece at a time as it plays - only what plays now and a little ahead is in memory (3 pieces of
 * SND_STREAM_CHUNK samples per stream). Before, whole songs were unpacked into RAM (3.2 MB song memory + 4.4 MB radio). ---- */
enum { SND_MUS_RADIO, SND_MUS_WORLD, SND_MUS };
/* path through snd_fopen (the chosen language's file first); start_s / len_s: a window of the file (len_s 0 = to the end).
 * Stops what the stream played. 1 = it plays (0: no audio / no file) */
int snd_mus_play(int slot, const char *path, f32 vol, f32 pitch, f32 start_s, f32 len_s);
void snd_mus_set(int slot, f32 vol, f32 pitch);
void snd_mus_stop(int slot);
int snd_mus_playing(int slot); /* 1 from snd_mus_play until its last sample has been heard */
f32 snd_mus_len(const char *path); /* the file's length in seconds (its header; 0 = missing) */
/* shared (stream.c): the decoder the backends read from (MusDec: above) */
int mus_open(MusDec *d, const char *path, f32 start_s, f32 len_s);
int mus_read(MusDec *d, s16 *out, int n); /* up to n samples (fewer at the end, 0 = ended) */
void mus_close(MusDec *d);
int mus_live(const MusDec *d);
void mus_rewind(MusDec *d); /* back to the first sample (a looping stream) */
void bra_decode_block(const u8 *in, s16 *out); /* (sound_load.c: one packed block of 1024 samples) */

/* the loading screen's song: <root>/load/intro.bra, looped until the first frame (main.c starts it, plat_swap stops it) */
void snd_intro_start(const char *root);

#endif
