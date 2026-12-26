/* 18-12: the title screen (see title.h) */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>

#include "title.h"
#include "icons.h"
#include "keys.h"
#include "../audio/audio.h"
#include "../render/render.h"

#define T_FADE 1.0f    /* the fade in from black */
#define T_SWOOP 2.4f   /* the camera down to him */
#define T_TURN 48.0f   /* seconds for the drone's whole turn round him */
#define D_RAD 104.0f   /* the drone: this far out ... */
#define D_HIGH 68.0f  /* ... and this high over him (about 33 degrees down; what it flies through is see-through: world_cutaway) */
#define T_MUSIC 1.2f   /* the song starts once the loading song has faded (one stream at a time) */

static struct {
    int phase;         /* 0 off, 1 the title, 2 the swoop down */
    f32 t, swoop_t;    /* seconds on the title / into the swoop */
    f32 ang;           /* the drone's angle round him */
    int music;         /* the song is playing */
    Sound *voice;      /* the announcer: RØDSKÆG RACERS! (once, as the picture comes up) */
    int said, refused;
    char path[256];
} T;

void title_init(Arena *a, const char *root, int on) {
    memset(&T, 0, sizeof T);
    if (on) T.voice = snd_load(a, root, "sfx/title_voice.bra");
    T.phase = on ? 1 : 0;
    T.ang = 2.2f;
    snprintf(T.path, sizeof T.path, "%s/load/menu.bra", root);
    if (on) LOG("title screen: on");
}

int title_on(void) { return T.phase != 0; }

void title_input(Input *in, f32 dt) {
    if (!T.phase) return;
    T.t += dt;
    T.ang += dt * 6.2831853f / T_TURN;
    if (T.phase == 1 && !T.music && T.t > T_MUSIC && !(plat_getenv("BRW_SHOT") && !plat_getenv("BRW_AUDIO_FORCE")) && !plat_getenv("BRW_MUTE")) {
        static f32 next_try;
        if (T.t > next_try) { /* (Wii / 3DS: refused while the loading song still plays out - again a moment later) */
            T.music = snd_stream_start(T.path, 0.4f, 1); /* (the song at half volume - the loading song plays at 0.8) */
            next_try = T.t + 0.25f;
            if (!T.music && !T.refused) T.refused = 1, LOG("title song: refused at %.1f s (the loading song still plays out?) - trying again", (double)T.t);
            if (T.music || T.t > 6.0f) { LOG("title song: %s", T.music ? T.path : "none (load/menu.bra: tools/dev/intro_music.py --name menu)"); if (!T.music) T.music = -1; }
        }
    }
    if (T.phase == 1 && !T.said && T.t > T_FADE * 0.7f) { /* the announcer, as the picture comes up out of the black */
        T.said = 1;
        if (T.voice) snd_play(T.voice, 1.0f, 1.0f, 0, 0);
    }
    const char *go = plat_getenv("BRW_TITLE_GO"); /* (test: "a key" after this many seconds) */
    int key = in->any || in->pressed != 0 || (go && T.t >= (f32)atof(go)); /* (any key / button at all) */
    if (T.phase == 1 && key && T.t > 0.4f) { /* (not a key still held from the loading) */
        T.phase = 2;
        T.swoop_t = 0;
        if (T.music > 0) snd_stream_stop(2.0f);
        LOG("title: a key - down to him");
    } else if (T.phase == 2 && (T.swoop_t += dt) >= T_SWOOP) {
        T.phase = 0;
        LOG("title: the game starts");
    }
    int quit = in->quit;
    memset(in, 0, sizeof *in); /* (the game gets nothing: he stands still) */
    in->quit = quit;
}

static f32 smooth(f32 k) { k = k < 0 ? 0 : k > 1 ? 1 : k; return k * k * (3.0f - 2.0f * k); }

void title_camera(Vec3 hero, Vec3 *eye, Vec3 *target) {
    if (!T.phase) return;
    f32 ang = T.ang, rad = D_RAD, high = D_HIGH;
    Vec3 tg = v3_add(hero, v3(0, 2.0f, 0));
    if (T.phase == 2) { /* round to the game's camera behind him, in and down */
        f32 k = smooth(T.swoop_t / T_SWOOP);
        Vec3 d = v3_sub(*eye, *target);
        f32 ga = atan2f(d.z, d.x), gr = sqrtf(d.x * d.x + d.z * d.z), gh = eye->y - hero.y;
        f32 da = remainderf(ga - ang, 6.2831853f);
        ang += da * k, rad += (gr - rad) * k, high += (gh - high) * k;
        tg = v3_add(tg, v3_scale(v3_sub(*target, tg), k));
    }
    *eye = v3_add(hero, v3(cosf(ang) * rad, high, sinf(ang) * rad));
    *target = tg;
}

void title_draw(int sw, int sh, f32 sc, f32 big) {
    if (!T.phase) return;
    f32 out = T.phase == 2 ? 1.0f - smooth(T.swoop_t / (T_SWOOP * 0.5f)) : 1.0f; /* (the words go as the camera swoops) */
    if (out > 0.01f) {
        u32 a8 = (u32)(out * 255.0f);
        r_quad2d(0, 0, (f32)sw, sh * 0.27f, 0, 0, 0, 0, 0, (u32)(out * 0x70)); /* (a dark band behind the name) */
        const char *nm = "REDBEARD RACERS"; /* (the Danish name; translated with the language choice later) */
        f32 ts = sc * 4.0f * (big < 1.0f ? 0.8f : 1.0f), tw = font_width(nm, ts);
        if (tw > sw * 0.92f) ts *= sw * 0.92f / tw, tw = font_width(nm, ts);
        font_draw_shadow(nm, (sw - tw) * 0.5f, sh * 0.07f, ts, 0xF2CD3700u | a8);
        /* (any key or button at all goes on - Input.any) */
        const char *t = plat_ctrl() == CTRL_KEYBOARD ? "[OK] PRESS ANY KEY TO CONTINUE" : "[OK] PRESS ANY BUTTON TO CONTINUE";
        f32 ps = sc * 2.0f * (big < 1.0f ? 0.75f : 1.0f);
        if (icon_text_width(t, ps) > sw * 0.9f) ps *= sw * 0.9f / icon_text_width(t, ps);
        f32 pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf(T.t * 4.0f)); /* (it pulses: "press me") */
        f32 pw = icon_text_width(t, ps);
        r_quad2d((sw - pw) * 0.5f - 6 * sc, sh * 0.80f - 4 * sc, pw + 12 * sc, 10 * ps + 8 * sc, 0, 0, 0, 0, 0, (u32)(out * 0x80));
        icon_text_draw(t, (sw - pw) * 0.5f, sh * 0.80f, ps, 0xffffff00u | (u32)(out * pulse * 255.0f));
    }
    if (T.t < T_FADE) r_quad2d(0, 0, (f32)sw, (f32)sh, 0, 0, 0, 0, 0, (u32)((1.0f - T.t / T_FADE) * 255.0f)); /* in from black */
}
