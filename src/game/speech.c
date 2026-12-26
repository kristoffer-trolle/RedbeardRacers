/* the spoken-line queue - see speech.h */
#include "speech.h"
#include "peds.h"
#include "../platform/platform.h"
#include "../audio/voicebank.h"

#define SPEECH_STALE 5.0 /* a line that waited longer than this is dropped */
#define SPEECH_MUTE 0.3f  /* round 69f: a line quieter than this is not heard - it is not said (it took a voice + a 1-3 s breath for nothing) */
#define SPEECH_FAINT 0.9f /* a faint line (far away) is only said if a voice is free right now - it never waits in the queue */

static f32 sp_rand(Sfx *x) {
    x->sp_rng = x->sp_rng * 1664525u + 1013904223u;
    return (f32)(x->sp_rng >> 8) / 16777216.0f;
}

/* a voice that may start a line now: free, its breath over, and the last start long enough ago (never two at once) */
static int ready_voice(const Sfx *x) {
    if (x->sp_now < x->sp_next) return -1;
    for (int v = 0; v < SPEECH_VOICES; v++)
        if (x->speech_ch[v] < 0 && x->sp_now >= x->sp_gap[v]) return v;
    return -1;
}

static void started(Sfx *x, int v, int ch, const Sound *s) {
    x->speech_ch[v] = ch;
    x->speech_s[v] = s;
    x->sp_next = x->sp_now + 0.9 + 0.9 * sp_rand(x); /* the next one starts 0.9-1.8 s later at the earliest */
}

static void start_next(Sfx *x) {
    int v;
    while (x->sqn > 0 && (v = ready_voice(x)) >= 0) {
        SpeechReq q = x->sq[0];
        for (int i = 1; i < x->sqn; i++) x->sq[i - 1] = x->sq[i];
        x->sqn--;
        if (x->sp_now - q.t > SPEECH_STALE) { vb_done(q.s); continue; }
        int ch = snd_play(q.s, q.vol, q.pitch, q.pan, 0);
        if (ch < 0) { vb_done(q.s); return; }
        started(x, v, ch, q.s);
        if (TESTENV("BRW_LOGSPEECH")) LOG("speech %.2f: line from ped %d on voice %d (waited %.2f, %d queued, vol %.2f pitch %.3f)", x->sp_now, q.ped, v, x->sp_now - q.t, x->sqn, q.vol, q.pitch);
        if (q.ped >= 0 && q.ped < MAX_PEDS) x->say_ch[q.ped] = ch;
        return; /* (one start per frame at most: the gap above keeps them apart anyway) */
    }
}

void speech_update(Sfx *x, double now) {
    x->sp_now = now;
    for (int v = 0; v < SPEECH_VOICES; v++)
        if (x->speech_ch[v] >= 0 && !snd_playing(x->speech_ch[v])) { /* a line just ended (or was stopped): a breath first */
            x->speech_ch[v] = -1;
            vb_done(x->speech_s[v]);
            x->speech_s[v] = NULL;
            f32 u = sp_rand(x), w = sp_rand(x);
            x->sp_gap[v] = now + 1.0 + (u + w); /* 1-3 s, most often around 2 (sum of two) */
        }
    start_next(x);
}

int speech_free(const Sfx *x) {
    return x->sqn == 0 && ready_voice(x) >= 0;
}

f32 g_speech_slow = 1.0f;
void speech_say(Sfx *x, const Sound *s, f32 vol, f32 pitch, f32 pan, int ped, int cut_in) {
    if (!s) return;
    pitch *= g_speech_slow; /* round 73: slow time */
    if (ped >= 0) pitch *= peds_pitch_mul(ped); /* round 66: mini figs squeak */
    int n = (int)(sizeof x->sq / sizeof x->sq[0]);
    if (cut_in) { /* important / direct dialogue: never queued or refused - played now, the chatter stops for it */
        for (int v = 0; v < SPEECH_VOICES; v++) {
            if (x->speech_ch[v] >= 0) snd_stop(x->speech_ch[v]);
            x->speech_ch[v] = -1;
            vb_done(x->speech_s[v]);
            x->speech_s[v] = NULL;
            x->sp_gap[v] = x->sp_now;
        }
        int ch = snd_play(s, vol, pitch, pan, 0);
        if (ch < 0) { vb_done(s); return; }
        started(x, 0, ch, s);
        x->sp_next += 0.6; /* (a little room around the important line) */
        if (ped >= 0 && ped < MAX_PEDS) x->say_ch[ped] = ch;
        if (TESTENV("BRW_LOGSPEECH")) LOG("speech %.2f: important line from ped %d", x->sp_now, ped);
        return;
    }
    int busy = ped >= 0 && ped < MAX_PEDS && x->say_ch[ped] >= 0 && snd_playing(x->say_ch[ped]);
    for (int i = 0; i < x->sqn && !busy; i++) busy = ped >= 0 && x->sq[i].ped == ped;
    if (busy) { /* round 69f: one person never talks on both voices (or queues a second line while talking) */
        vb_done(s);
        return;
    }
    if (vol < SPEECH_MUTE || (vol < SPEECH_FAINT && !speech_free(x))) {
        if (TESTENV("BRW_LOGSPEECH")) LOG("speech %.2f: too faint (%.2f), line from ped %d not said", x->sp_now, vol, ped);
        vb_done(s);
        return;
    }
    if (x->sqn >= n) { /* full: this one is not said */
        if (TESTENV("BRW_LOGSPEECH")) LOG("speech %.2f: queue full, line from ped %d refused", x->sp_now, ped);
        vb_done(s);
        return;
    }
    int k = x->sqn++;
    x->sq[k].s = s, x->sq[k].vol = vol, x->sq[k].pitch = pitch, x->sq[k].pan = pan, x->sq[k].ped = ped, x->sq[k].t = x->sp_now;
    start_next(x);
}

void speech_cancel(Sfx *x, int ped) {
    if (ped < 0 || ped >= MAX_PEDS) return;
    if (x->say_ch[ped] >= 0) { snd_stop(x->say_ch[ped]); x->say_ch[ped] = -1; }
    int j = 0;
    for (int i = 0; i < x->sqn; i++)
        if (x->sq[i].ped != ped) x->sq[j++] = x->sq[i];
        else vb_done(x->sq[i].s);
    x->sqn = j;
}
