#include "radio.h"

#include <stdio.h>
#include <string.h>

#include "../audio/audio.h"
#include "../platform/platform.h"

/* the playlist: every tune on the disc that is music (no jingles), in a fixed shuffled order */
static const char *k_tunes[] = {"theme", "hook", "alien", "knight", "amazon", "builder", "parrot", "rocket", "royal", "forest",
                                "skull", "ice", "island", "cannon", "luck", "magma", "armor", "docks", "meteor", "pyrmid",
                                "gold", "sphinx", "stars", "moat", "tomb", "ufo", "whip", "witch", "rracer"};
#define NTUNES (int)(sizeof k_tunes / sizeof k_tunes[0])
#define PIECE_T 30.0f /* seconds of each tune */
#define FADE_T 1.5f
#define TUNES_PER_NEWS 2

/* news items per subject (files radio/<subject>_<n>.bra) */
enum { N_ADM, N_KNI, N_CAR, N_KILL, N_GOLD, N_CITY, N_PIR, N_MISC, N_COUNT };
static const char *k_subj[N_COUNT] = {"adm", "kni", "car", "kill", "gold", "city", "pir", "misc"};
static const int k_nsubj[N_COUNT] = {3, 2, 3, 2, 1, 2, 2, 8};

static const char *g_root;
static int g_on, g_state; /* 0 music, 1 news */
static int g_tune, g_since_news, g_cycle[N_COUNT];
static f32 g_t, g_fade, g_gap;
static char g_piece[4][160]; /* the news: its files */
static int g_np, g_pi, g_playing;
static RadioNews g_last; /* what was already in the news */
static u32 g_rng = 2024;
static int g_jingle;  /* next jingle (radio/jingle_<n>.bra) */
/* 21-12: everything STREAMED (snd_mus_*, stream.c) - a piece of the file at a time as it plays. Before: whole tunes and
 * jingles unpacked into a 4.4 MB buffer */
static int g_tries, g_njingle;
static f32 g_started; /* seconds since the last start (the 3DS's DSP reports a new sound as playing a moment later) */
static char g_cur[160];
/* 16-12: pirate radio (the pirate host bought in Radio Bricks' studio): only the pirate clip (radio/pirate_<n>.bra) and the singer's
 * shanties (music/shanty_<n>.bra), each played whole, one after the other - no LEGO Racers tunes, no news */
static void stop(void);
static int g_pir, g_pir_i, g_npir_clip, g_npir_song, g_npir_dance;
void radio_pirate(int on) {
    if (on == g_pir) return;
    g_pir = on;
    if (g_on) { stop(); g_on = 0; g_state = 0; } /* (the next update starts the other playlist) */
    g_pir_i = 0;
}
static int alive(void) { return g_playing && (snd_mus_playing(SND_MUS_RADIO) || g_started < 0.3f); }

static void stop(void) {
    if (g_playing) snd_mus_stop(SND_MUS_RADIO);
    g_playing = 0;
}

static u32 rnd(void) { return g_rng = g_rng * 1664525u + 1013904223u; }

void radio_init(const char *root) {
    g_root = root;
    g_tune = (int)(plat_time() * 7.0) % NTUNES;
    g_rng ^= (u32)(plat_time() * 1000.0);
    for (g_njingle = 0; g_njingle < 8; g_njingle++) { /* (the jingles that exist: counted once, not looked for each time) */
        char p[300];
        snprintf(p, sizeof p, "%s/radio/jingle_%d.bra", root, g_njingle);
        if (!snd_there_lang(p)) break;
    }
    for (int k = 0; k < 3; k++) { /* (the pirate radio's clips, the shanties, the parts of Pirat-dans) */
        int *n = k == 2 ? &g_npir_dance : k ? &g_npir_song : &g_npir_clip;
        for (*n = 0; *n < 8; (*n)++) {
            char p[300];
            snprintf(p, sizeof p, k == 2 ? "%s/music/party_%d.bra" : k ? "%s/music/shanty_%d.bra" : "%s/radio/pirate_%d.bra", root, *n);
            if (!snd_there_lang(p)) break;
        }
    }
    LOG("radio: %d jingles, pirate radio %d clips + %d shanties + Pirat-dans in %d parts", g_njingle, g_npir_clip, g_npir_song, g_npir_dance);
}



static void start_tune(void) {
    stop();
    if (g_tries >= NTUNES) return; /* (no tunes at all) */
    f32 start = 0, len = 0;
    if (g_pir) { /* pirate radio (20-12): the clip, the sea shanty, Pirat-dans (its parts one after the other), round again */
        int n_ = 2 + g_npir_dance, n = g_pir_i++, round = n / n_, at = n % n_;
        if (at == 0 && g_npir_clip) snprintf(g_cur, sizeof g_cur, "%s/radio/pirate_%d.bra", g_root, round % g_npir_clip);
        else if (at == 1 && g_npir_song) snprintf(g_cur, sizeof g_cur, "%s/music/shanty_%d.bra", g_root, round % g_npir_song);
        else if (at >= 2) snprintf(g_cur, sizeof g_cur, "%s/music/party_%d.bra", g_root, at - 2);
        else if ((g_npir_clip || g_npir_song) && ++g_tries < 8) { start_tune(); return; } /* (that one missing: the next) */
        else return; /* (nothing to play) */
    } else { /* a LEGO Racers tune: PIECE_T + 2 s from a random point */
        snprintf(g_cur, sizeof g_cur, "%s/music/%s.bra", g_root, k_tunes[g_tune % NTUNES]);
        f32 L = snd_mus_len(g_cur);
        if (L <= 0) { /* not ripped: the next one (a whole round of misses = no music) */
            g_tune++;
            if (++g_tries < NTUNES) start_tune();
            return;
        }
        len = PIECE_T + 2.0f;
        start = L > len ? (f32)((rnd() >> 8) % 10000u) / 10000.0f * (L - len) : 0.0f;
    }
    if (!snd_mus_play(SND_MUS_RADIO, g_cur, 0.0f, 1.0f, start, len)) { /* (no audio / unreadable) */
        if (g_pir && ++g_tries < 8) start_tune();
        else if (!g_pir) g_tune++, ++g_tries;
        return;
    }
    g_tries = 0;
    g_playing = 1;
    g_started = 0;
    g_t = 0;
    g_fade = 0;
    LOG("radio: %s", g_pir ? g_cur : k_tunes[g_tune % NTUNES]);
}

static int pick(int subj) { return g_cycle[subj]++ % k_nsubj[subj]; }

static void start_news(const RadioNews *n) {
    stop();
    g_last = *n;
    g_np = g_pi = 0;
    if (g_njingle > 0) { /* sung news / jingles (our own songs): those first */
        snprintf(g_piece[g_np++], sizeof g_piece[0], "%s/radio/jingle_%d.bra", g_root, g_jingle % g_njingle);
        g_jingle = (g_jingle + 1) % g_njingle;
    } else { /* the two most newsworthy things since the last news, else silly news */
        int subj[2], ns = 0;
        static RadioNews last_tts;
        if (n->adm > last_tts.adm) subj[ns++] = N_ADM;
        if (n->kni > last_tts.kni && ns < 2) subj[ns++] = N_KNI;
        if (n->cars > last_tts.cars && ns < 2) subj[ns++] = N_CAR;
        if (n->kills > last_tts.kills + 2 && ns < 2) subj[ns++] = N_KILL;
        if (n->gold >= 30 && n->gold > last_tts.gold + 10 && ns < 2) subj[ns++] = N_GOLD;
        if (ns < 2 && (rnd() & 1)) subj[ns++] = n->zone == 1 ? N_PIR : N_CITY;
        while (ns < 2) subj[ns++] = N_MISC;
        last_tts = *n;
        snprintf(g_piece[g_np++], sizeof g_piece[0], "%s/radio/intro_%d.bra", g_root, (int)((rnd() >> 10) % 3));
        for (int k = 0; k < 2; k++)
            snprintf(g_piece[g_np++], sizeof g_piece[0], "%s/radio/%s_%d.bra", g_root, k_subj[subj[k]], pick(subj[k]));
        snprintf(g_piece[g_np++], sizeof g_piece[0], "%s/radio/outro_%d.bra", g_root, (int)((rnd() >> 12) % 3));
    }
    g_gap = 0.3f;
    LOG("radio: news, %d pieces (%s)", g_np, g_piece[0]);
}

static const char *g_song;
static f32 g_song_loop;
void radio_song(const char *name, f32 loop_s) {
    if (!g_root || name == g_song) return;
    char p[160];
    if (name) {
        snprintf(p, sizeof p, "%s/music/%s.bra", g_root, name);
        if (snd_mus_len(p) <= 0) return;
        stop();
        if (!snd_mus_play(SND_MUS_RADIO, p, 0.0f, 1.0f, 0, 0)) return;
        snprintf(g_cur, sizeof g_cur, "%s", p);
        g_playing = 1, g_started = 0;
        LOG("radio: the song %s", name);
    } else stop();
    g_song = name, g_song_loop = loop_s;
    g_on = 0, g_state = 0; /* (after it the radio starts afresh) */
}

void radio_update(f32 dt, f32 vol, int next, const RadioNews *n) {
    if (!g_root) return;
    g_started += dt;
    if (g_song) {
        if (next) { radio_song(NULL, 0); return; }
        if (!alive()) g_playing = snd_mus_play(SND_MUS_RADIO, g_cur, 0.0f, 1.0f, g_song_loop, 0), g_started = 0;
        snd_mus_set(SND_MUS_RADIO, 1.25f * vol, 1.0f);
        return;
    }
    if (vol <= 0.001f) { /* off: the next time it comes on, a new tune */
        if (g_on) {
            stop();
            g_on = 0;
            g_state = 0;
            g_tune++;
        }
        return;
    }
    if (!g_on) {
        g_on = 1;
        g_state = 0;
        g_tries = 0;
        start_tune();
    }
    if (g_state == 0) { /* a piece of a tune: fades in, ~30 s, fades out */
        if (!g_playing) { /* (nothing started - no audio, nothing ripped: try again now and then) */
            if ((g_t += dt) > 2.0f) g_t = 0, g_tries = 0, start_tune();
            return;
        }
        g_t += dt;
        if ((g_t > PIECE_T && !g_pir) || next) g_fade -= dt / FADE_T;
        else g_fade = g_pir ? 1.0f : MIN(1.0f, g_fade + dt / FADE_T); /* (pirate radio: whole, no fade in - the clip starts with its hook) */
        snd_mus_set(SND_MUS_RADIO, (g_pir ? 1.1f : 0.85f) * vol * MAX(0.0f, g_fade), 1.0f); /* (the tunes -15 %, round 42; the news/jingles below unchanged) */
        if (next || g_fade < 0 || !alive()) {
            g_tune++;
            if (!next && !g_pir && ++g_since_news >= TUNES_PER_NEWS) {
                g_since_news = 0;
                g_state = 1;
                start_news(n);
            } else {
                start_tune();
            }
        }
        return;
    }
    /* the news: the pieces one after the other, a short pause between them, then back to the music */
    f32 nv = g_np == 1 ? vol * 1.3f : MIN(1.5f, vol * 2.2f);
    if (next) { /* skip the news (also in the middle of a piece) */
        stop();
        g_pi = g_np;
        g_gap = 0;
    }
    if (alive()) {
        snd_mus_set(SND_MUS_RADIO, nv, 1.0f);
        return;
    }
    g_playing = 0;
    if ((g_gap -= dt) > 0) return;
    while (g_pi < g_np) {
        if (snd_mus_play(SND_MUS_RADIO, g_piece[g_pi++], nv, 1.0f, 0, 0)) {
            g_playing = 1;
            g_started = 0;
            g_gap = 0.35f;
            return;
        }
    }
    g_state = 0;
    start_tune();
}
