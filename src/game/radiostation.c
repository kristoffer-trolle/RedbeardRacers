/* Radio Bricks' studio - see radiostation.h */
#include "radiostation.h"
#include "../platform/platform.h"
#include "../audio/audio.h"
#include "builds.h"
#include "radio.h"
#include "atmos.h"
#include "speech.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define RS_IN 14.0f /* full loudness inside the studio */
#define RS_R 46.0f  /* heard up to here */

static const Sound *g_static;
static int g_ch = -1, g_dead, g_kills, g_pirate;
static f32 g_dead_t, g_log_t;
static VoiceSet *g_hosts[2]; /* what the two outside say: line n of the first, line n of the second answers it */
static struct { f32 t, duck; int n, answer; } g_talk;

/* the sound of a radio searching for a station (16-12: not plain static - a dial being turned): a seamless 8 s loop at
 * 22050 Hz. The dial wanders (slow periodic curves, so the loop joins); the hiss swells and fades; passing a station, a heterodyne
 * whistle glides down to nothing and a scrap of its programme comes through (a voice-like buzz with syllables, a few chords, a time
 * beep, a higher voice) before it drifts away again; now and then a crackle. Made here, no sound file. */
static f32 rs_frand(u32 *r) { *r = *r * 1664525u + 1013904223u; return (f32)(*r >> 8) / 16777216.0f; }
static const Sound *static_sound(Arena *a) {
    enum { RATE = 8000, N = RATE * 8 }; /* (21-12: it is noise anyway - 128 KB, was 344 KB at 22 kHz) */
    const f32 TAU = 6.2831853f, L = (f32)N / RATE;
    Sound *s = arena_alloc(a, sizeof(Sound), 8);
    s16 *d = arena_alloc(a, N * sizeof(s16), 32);
    if (!s || !d) return NULL;
    static const f32 st[4] = {0.22f, 0.71f, 0.47f, 0.845f}; /* where the stations are on the dial */
    u32 r = 4711u;
    f32 lp = 0, lp2 = 0, hp = 0, wph = 0, cph[3] = {0, 0, 0}, vph = 0, crk = 0, fade = 1.0f, fade_to = 1.0f;
    double sum2 = 0;
    for (int i = 0; i < N; i++) {
        f32 t = (f32)i / RATE, u = t / L;
        f32 pos = 0.52f + 0.28f * sinf(TAU * u) + 0.14f * sinf(TAU * 3.0f * u + 1.0f) + 0.05f * sinf(TAU * 7.0f * u + 2.3f);
        f32 dmin = 1.0f, sig[4];
        for (int k = 0; k < 4; k++) {
            f32 dd = fabsf(pos - st[k]);
            if (dd < dmin) dmin = dd;
            sig[k] = expf(-(dd / 0.022f) * (dd / 0.022f));
        }
        f32 strong = MAX(MAX(sig[0], sig[1]), MAX(sig[2], sig[3]));
        /* the hiss: band-limited (AM radio), fading in and out */
        if ((i & 127) == 0) fade_to = 0.55f + 0.45f * rs_frand(&r);
        fade += (fade_to - fade) * 0.0022f; /* (per-sample constants scaled for the lower rate) */
        f32 n = rs_frand(&r) * 2.0f - 1.0f;
        lp += (n - lp) * 0.8f;
        lp2 += (lp - lp2) * 0.8f;
        hp += (lp2 - hp) * 0.083f;
        f32 v = (lp2 - hp) * 1.6f * fade * (1.0f - 0.8f * strong);
        /* the whistle: near a station a tone that glides down as the dial closes in */
        if (dmin < 0.11f) {
            f32 f = 7000.0f * dmin + 60.0f, amp = 0.32f * expf(-(dmin / 0.05f) * (dmin / 0.05f)) * (1.0f - strong);
            wph += TAU * f / RATE;
            if (wph > TAU) wph -= TAU;
            v += sinf(wph) * amp;
        }
        /* what comes through from each station */
        if (sig[0] > 0.01f) { /* a man talking: a buzzy 120 Hz voice, syllables 5 a second */
            vph += TAU * (118.0f + 12.0f * sinf(TAU * 0.7f * t)) / RATE;
            if (vph > TAU) vph -= TAU;
            f32 buzz = 0;
            for (int h = 1; h <= 9; h++) buzz += sinf(vph * h) * (h == 3 || h == 4 ? 0.5f : 0.18f) / h * 3.0f;
            f32 syl = MAX(0.0f, sinf(TAU * 5.1f * t)) * (0.6f + 0.4f * sinf(TAU * 1.3f * t));
            v += buzz * syl * 0.25f * sig[0];
        }
        if (sig[1] > 0.01f) { /* music: chords changing every 0.45 s */
            static const f32 ch[4][3] = {{261.6f, 329.6f, 392.0f}, {220.0f, 261.6f, 329.6f}, {174.6f, 220.0f, 261.6f}, {196.0f, 246.9f, 293.7f}};
            int c = (int)(t / 0.45f) & 3;
            f32 m = 0;
            for (int k = 0; k < 3; k++) {
                cph[k] += TAU * ch[c][k] / RATE;
                if (cph[k] > TAU) cph[k] -= TAU;
                m += sinf(cph[k]) + 0.3f * sinf(cph[k] * 2.0f);
            }
            v += m * 0.11f * sig[1];
        }
        if (sig[2] > 0.01f) v += (fmodf(t, 1.0f) < 0.12f ? sinf(TAU * 1000.0f * t) : 0.0f) * 0.3f * sig[2]; /* a time signal: pip */
        if (sig[3] > 0.01f) { /* a higher voice */
            f32 ph = TAU * (190.0f + 30.0f * sinf(TAU * 0.9f * t)) * t, buzz = 0;
            for (int h = 1; h <= 6; h++) buzz += sinf(ph * h) / h;
            v += buzz * MAX(0.0f, sinf(TAU * 4.3f * t + 0.5f)) * 0.22f * sig[3];
        }
        /* crackles */
        if (rs_frand(&r) < 0.0007f) crk = 0.9f * (rs_frand(&r) < 0.5f ? -1.0f : 1.0f);
        v += crk;
        crk *= -0.58f;
        f32 o = CLAMP(v * 9000.0f, -32000.0f, 32000.0f);
        d[i] = (s16)o;
        sum2 += (double)o * o;
    }
    f32 rms = (f32)sqrt(sum2 / N), k = rms > 1.0f ? 3200.0f / rms : 1.0f; /* (rms ~3200, as the plain noise was) */
    for (int i = 0; i < N; i++) d[i] = (s16)CLAMP(d[i] * k, -30000.0f, 30000.0f);
    s->data = d;
    s->n = N;
    s->rate = RATE;
    return s;
}

static void show(World *w, int b, int on) {
    __typeof__(w->brk[0]) *br = &w->brk[b];
    w->inst[br->inst].hidden = !on;
    for (int t = 0; t < br->nt; t++) {
        u16 *sf = &w->tris[br->t0 + t].surf;
        if (on && *sf == 3) *sf = 1;
        else if (!on && *sf == 1) *sf = 3; /* (walls -> go_thru, as hide_prop) */
    }
    br->wait = 0;
}

/* the pirate host for sale on the chair: offered (ghost + price + arrow) only while the station is off the air.
 * builds[].bought 2 = not for sale now (no ghost, no tag: builds.c only shows bought == 0) */
static void offer(World *w, int on) {
    if (!w->radio_on || w->radio_build < 0 || w->radio_build >= w->nbuilds) return;
    __typeof__(w->builds[0]) *b = &w->builds[w->radio_build];
    if (on) { builds_set(w, w->radio_build, 0); return; }
    b->bought = 2;
    w->inst[b->inst].hidden = 1;
    w->inst[b->ghost].hidden = 1;
}

void radiost_init(World *w, Arena *a) {
    g_ch = -1, g_dead = 0, g_kills = 0, g_dead_t = 0, g_pirate = 0;
    g_static = static_sound(a);
    if (g_static && TESTENV("BRW_DUMP_STATIC")) { /* test: the loop as a .wav (mono 16-bit) to listen to */
        FILE *f = fopen(TESTENV("BRW_DUMP_STATIC"), "wb");
        if (f) {
            u32 n = g_static->n * 2, rate = g_static->rate, h[11] = {0x46464952, 36 + n, 0x45564157, 0x20746d66, 16, 0x00010001, rate, rate * 2, 0x00100002, 0x61746164, n};
            fwrite(h, 4, 11, f);
            fwrite(g_static->data, 2, g_static->n, f);
            fclose(f);
        }
    }
    g_hosts[0] = vb_set("voices_tts/rka_%d.bra", 8), g_hosts[1] = vb_set("voices_tts/rkb_%d.bra", 8);
    g_talk.t = 2.0f, g_talk.duck = 0, g_talk.n = g_talk.answer = 0;
    radio_pirate(0);
    w->radio_pirate = 0;
    if (!w->radio_on) return;
    offer(w, 0);
    for (int i = 0; i < w->radio_nbar; i++) show(w, w->radio_bar0 + i, 0); /* (the barricade only comes the second time) */
}

int radiost_dead(void) { return g_dead; }
int radiost_pirate(void) { return g_pirate; }

int radiost_owns(const World *w, int b) {
    return w->radio_on && ((b >= w->radio_brk0 && b < w->radio_brk0 + w->radio_nbrk) || (b >= w->radio_bar0 && b < w->radio_bar0 + w->radio_nbar));
}

static f32 near_vol(const World *w, Vec3 me) {
    if (!w->radio_on) return 0.0f;
    Vec3 d = v3_sub(me, w->radio_c);
    f32 dl = sqrtf(d.x * d.x + d.z * d.z);
    if (dl > RS_R || fabsf(d.y) > 25.0f) return 0.0f;
    return dl < RS_IN ? 0.55f : 0.55f * powf(1.0f - (dl - RS_IN) / (RS_R - RS_IN), 1.3f);
}

f32 radiost_volume(const World *w, Vec3 me) { return g_dead ? 0.0f : near_vol(w, me) * (g_talk.duck > 0 ? 0.3f : 1.0f); } /* (lower while the hosts outside talk) */

#define TALK_R 48.0f
static int host_out(const Play *p, int k) { /* one of the two outside, there and able to talk: his ped, else -1 */
    int i = p->peds->post_ped[p->w->radio_out + k] - 1;
    if (i < 0) return -1;
    const Ped *o = &p->peds->p[i];
    return o->active && o->state == PED_WALK && o->hp > 0 && o->flee_t <= 0 && o->frozen_t <= 0 && !o->hostile ? i : -1;
}
static void hosts_talk(Play *p, f32 dt) {
    const World *w = p->w;
    g_talk.duck -= dt;
    if (!w->radio_out || g_dead || g_pirate || (g_talk.t -= dt) > 0) return;
    int i = host_out(p, g_talk.answer), n = g_hosts[0] ? vb_count(g_hosts[0]) : 0;
    f32 d = i >= 0 ? v3_dist_xz(p->peds->p[i].a.pos, p->me) : 1e9f;
    if (!n || d > TALK_R || fabsf(p->peds->p[i].a.pos.y - p->me.y) > 20.0f) { g_talk.answer = 0, g_talk.t = 1.0f; return; }
    const Sound *s = vb_pick(g_hosts[g_talk.answer], (u32)(g_talk.n % n));
    if (!s) { vb_urgent(g_hosts[g_talk.answer]); g_talk.t = 0.3f; return; } /* (being read in) */
    f32 len = (f32)s->n / (f32)MAX(s->rate, 1u);
    speech_say(p->sfx, s, 3.4f * powf(1.0f - d / (TALK_R + 6.0f), 1.2f), 1.0f, play_pan_of(p, p->peds->p[i].a.pos), i, 1);
    if (TESTENV("BRW_LOGRADIO")) LOG("radio station: host %d outside says line %d, %.0f away", g_talk.answer, g_talk.n % n, d);
    g_talk.duck = len + 0.8f;
    g_talk.t = len + (g_talk.answer ? play_rnd(6.0f, 9.0f) : 0.35f);
    if (g_talk.answer) g_talk.n++;
    g_talk.answer = !g_talk.answer;
}

void radiost_lights(const World *w, Vec3 eye, f32 night, double now) {
    if (!w->radio_on || !w->nradio_lamp || g_dead) return; /* (off the air: dark) */
    f32 d2 = v3_dist2_xz(eye, w->radio_c), far = night > 0.02f ? 260.0f : 130.0f;
    Vec3 out = v3_sub(w->radio_lamp[0], w->radio_c), to = v3_sub(eye, w->radio_c);
    if (d2 > far * far || out.x * to.x + out.z * to.z < 0) return; /* (seen from behind: nothing) */
    int step = (int)(now * 3.0);
    for (int i = 0; i < w->nradio_lamp; i++) { /* every other one lit, taking turns */
        int on = ((i + step) & 1) == 0;
        if (on) atmos_glow(w->radio_lamp[i], 1.6f + 1.6f * night, 1.0f);
    }
    if (night > 0.02f && w->radio_out) /* light on the grass where the two stand */
        atmos_pool(v3_scale(v3_add(w->posts[w->radio_out].pos, w->posts[w->radio_out + 1].pos), 0.5f), 14.0f * night);
}

void radiost_update(Play *p, f32 dt, f32 radio_vol) {
    World *w = p->w;
    if (!w->radio_on) return;
    Combat *c = p->cmb;
    if (TESTENV("BRW_RADIO_KILL") && p->frame == atoi(TESTENV("BRW_RADIO_KILL"))) show(w, w->radio_brk0, 0); /* (test: the mic gone at frame n) */
    int mic = w->inst[w->brk[w->radio_brk0].inst].hidden, host = p->peds->post_wait[w->radio_post] > 0;
    if (!g_dead && (mic || host)) { /* off the air */
        g_dead = 1, g_dead_t = 0, g_kills++;
        snprintf(c->msg, sizeof c->msg, g_pirate ? "[RADIO][PIRATE][X] THE PIRATE RADIO IS OFF THE AIR!" : "[RADIO][X] RADIO BRICKS IS OFF THE AIR!");
        c->msg_t = 4.0f;
        if (TESTENV("BRW_LOGRADIO")) LOG("radio station: off the air (%s), %d. time%s", mic ? "the microphone" : "the host", g_kills, g_pirate ? " (pirate radio)" : "");
        g_pirate = 0, w->radio_pirate = 0; /* (the timer brings Radio Bricks back) */
        radio_pirate(0);
        offer(w, 0); /* (the pirate's flag goes; bought == 1 no more) */
    }
    { /* a pirate host for sale on the chair - once the host is dead (a smashed mic alone: he still sits there) */
        int want = g_dead && host && !g_pirate;
        __typeof__(w->builds[0]) *b = w->radio_build >= 0 && w->radio_build < w->nbuilds ? &w->builds[w->radio_build] : NULL;
        if (b && want && b->bought == 2) offer(w, 1);
        if (b && !want && b->bought == 0) offer(w, 0);
    }
    if (w->radio_build >= 0 && w->radio_build < w->nbuilds && w->builds[w->radio_build].bought == 1) {
        if (g_dead) { /* 16-12: bought - the old host is cleared away, a pirate takes the chair, pirate radio on the air */
            g_dead = 0, g_pirate = 1, w->radio_pirate = 1;
            radio_pirate(1);
            int gone = peds_clear_dead_near(p->peds, w->posts[w->radio_post].pos, 16.0f);
            for (int i = 0; i < w->radio_nbrk; i++) show(w, w->radio_brk0 + i, 1); /* (a new mic, speakers, computers) */
            for (int k = 0; k < 3; k++) p->peds->post_wait[w->radio_post + k] = 0;
            for (int k = 0; k < w->nposts; k++) if (w->posts[k].pad & 16) p->peds->post_wait[k] = 0; /* (the guards outside: at once) */
            p->peds->angry[w->posts[w->radio_post].group & 63] = 0;
            if (p->sfx->magic) snd_play(p->sfx->magic, 0.8f, 1.0f, 0, 0);
            if (TESTENV("BRW_LOGRADIO")) LOG("radio station: pirate host bought, pirate radio on the air (%d dead cleared away)", gone);
        } else if (!g_pirate) offer(w, 0); /* (bought while on the air - a test: not for sale now) */
    }
    static f32 back = -1.0f;
    if (back < 0) back = TESTENV("BRW_RADIO_BACK") ? (f32)atof(TESTENV("BRW_RADIO_BACK")) : RS_BACK; /* (test: sooner) */
    if (g_dead && (g_dead_t += dt) >= back) { /* back: everything as it was - and barricaded */
        g_dead = 0;
        for (int i = 0; i < w->radio_nbrk; i++) show(w, w->radio_brk0 + i, 1);
        for (int i = 0; i < w->radio_nbar; i++) show(w, w->radio_bar0 + i, 1);
        for (int k = 0; k < 3; k++) p->peds->post_wait[w->radio_post + k] = 0;
        snprintf(c->msg, sizeof c->msg, "[RADIO][OK] RADIO BRICKS IS BACK ON AIR!");
        c->msg_t = 4.0f;
        if (p->sfx->magic && v3_len(v3_sub(p->me, w->radio_c)) < 80.0f) snd_play(p->sfx->magic, 0.8f, 1.0f, 0, 0);
        if (TESTENV("BRW_LOGRADIO")) LOG("radio station: back on the air, barricaded");
    }
    hosts_talk(p, dt);
    /* the hiss: where a radio would play */
    f32 v = g_dead ? MAX(radio_vol, near_vol(w, p->me)) * 0.8f : 0.0f; /* (clearly there, but under the music it replaces: 1.3 was too loud) */
    if (v > 0.005f && g_static) {
        if (g_ch < 0 || !snd_playing(g_ch)) g_ch = snd_play(g_static, v, 1.0f, 0, 1);
        else snd_set(g_ch, v, 1.0f, 0);
    } else if (g_ch >= 0) {
        snd_stop(g_ch);
        g_ch = -1;
    }
    if (TESTENV("BRW_LOGRADIO") && (g_log_t += dt) >= 1.0f) {
        g_log_t = 0;
        LOG("radio station: %s %.0f s, radio %.2f, studio %.0f away, host post wait %.0f", g_dead ? "dead" : "on", g_dead_t, radio_vol,
            v3_len(v3_sub(p->me, w->radio_c)), p->peds->post_wait[w->radio_post]);
    }
}
