/* 22-12: the weather (see weather.h) */
#include "weather.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../asset/meshbuild.h"
#include "../audio/audio.h"
#include "../platform/platform.h"
#include "../render/render.h"

enum { DAY_PLAIN, DAY_SUNNY, DAY_CLOUDY };
enum { WX_NONE, WX_RAIN, WX_STORM };
#define RAIN_B 26.0f /* the rain's box round the camera: half width */
#define RAIN_H 40.0f /* ... and height */
#if defined(__3DS__) && !defined(BRW_N3DS)
#define RAIN_N 160
#else
#define RAIN_N 300
#endif

static struct {
    int ok, test, day, ev;
    f32 last_tt, ev_wait, ev_left;
    u32 nev; /* spells so far */
    f32 k_sun, k_cloud, k_rain, k_storm, out; /* (eased towards the day's / the spell's: no jumps) */
    f32 flash, flash_wait, thunder_in, thunder_vol, fall, rot;
    u32 rng;
    Model *rain;
    Sound *s_rain, *s_thunder;
    int ch_rain;
} W;

static f32 rndf(void) { W.rng = W.rng * 1664525u + 1013904223u; return (f32)(W.rng >> 8) / 16777216.0f; }
static u32 mix(u32 a, u32 b, f32 t) {
    t = CLAMP(t, 0.0f, 1.0f);
    u32 r = 0;
    for (int s = 0; s < 24; s += 8) {
        f32 ca = (f32)((a >> s) & 255), cb = (f32)((b >> s) & 255);
        r |= (u32)(ca + (cb - ca) * t) << s;
    }
    return r;
}
static u32 dim(u32 c, f32 k) {
    return (u32)(((c >> 16) & 255) * k) << 16 | (u32)(((c >> 8) & 255) * k) << 8 | (u32)((c & 255) * k);
}

void weather_init(Arena *a, const char *root, int test) {
    memset(&W, 0, sizeof W);
    W.test = test;
    W.rng = test ? 0x5EA7u : (u32)(plat_time() * 1000.0) ^ 0x9E3779B9u;
    W.ev_wait = 4.0f * 60.0f + rndf() * 8.0f * 60.0f; /* the first spell: 4-12 minutes in */
    W.flash_wait = 3.0f;
    W.ch_rain = -1;
    W.last_tt = -1.0f;
    W.s_rain = snd_load(a, root, "sfx/rain.bra");
    W.s_thunder = snd_load(a, root, "sfx/thunder.bra");
    MeshBuilder mb;
    if (mb_begin(&mb, a, RAIN_H + 4.0f)) { /* the streaks: two crossed thin quads each, light blue-grey, see-through */
        mb.alpha_rgb = 1;
        u32 rs = 0x7A11u;
        for (int i = 0; i < RAIN_N; i++) {
            rs = rs * 1664525u + 1013904223u;
            f32 x = ((f32)((rs >> 8) & 1023) / 1023.0f * 2.0f - 1.0f) * RAIN_B;
            rs = rs * 1664525u + 1013904223u;
            f32 z = ((f32)((rs >> 8) & 1023) / 1023.0f * 2.0f - 1.0f) * RAIN_B;
            rs = rs * 1664525u + 1013904223u;
            f32 y = (f32)((rs >> 8) & 1023) / 1023.0f * RAIN_H, l = 1.6f + (f32)((rs >> 20) & 63) / 63.0f * 1.2f, hw = 0.045f;
            u32 c = 0x78d8e4f0;
            Vec3 p0[4] = {v3(x - hw, y, z), v3(x + hw, y, z), v3(x + hw, y + l, z), v3(x - hw, y + l, z)};
            Vec3 p1[4] = {v3(x, y, z - hw), v3(x, y, z + hw), v3(x, y + l, z + hw), v3(x, y + l, z - hw)};
            u32 cc[4] = {c, c, c & 0x00ffffff, c & 0x00ffffff}; /* (fading up the streak: a drop's tail) */
            f32 uv[8] = {0};
            mb_quad4(&mb, p0, uv, cc);
            mb_quad4(&mb, p1, uv, cc);
            Vec3 q0[4] = {p0[3], p0[2], p0[1], p0[0]}, q1[4] = {p1[3], p1[2], p1[1], p1[0]};
            u32 cr[4] = {cc[3], cc[2], cc[1], cc[0]};
            mb_quad4(&mb, q0, uv, cr);
            mb_quad4(&mb, q1, uv, cr);
        }
        W.rain = mb_finish(&mb, "rain");
    }
    const char *f = plat_getenv("BRW_WEATHER"); /* test: this weather from the start */
    if (f) {
        if (!strcmp(f, "sunny")) W.day = DAY_SUNNY, W.k_sun = 1;
        else if (!strcmp(f, "cloudy")) W.day = DAY_CLOUDY, W.k_cloud = 1;
        else if (!strcmp(f, "rain") || !strcmp(f, "storm")) {
            W.ev = !strcmp(f, "storm") ? WX_STORM : WX_RAIN, W.ev_left = 1e9f, W.k_rain = 1, W.k_storm = W.ev == WX_STORM;
            W.k_cloud = 1, W.flash_wait = 0.5f;
        }
        LOG("weather: %s (test)", weather_name());
    }
    W.ok = 1;
}

static void ease(f32 *k, f32 to, f32 rate) { *k += CLAMP(to - *k, -rate, rate); }

void weather_update(f32 dt, f32 tod, f32 outdoors) {
    if (!W.ok) return;
    W.out = outdoors;
    f32 tt = tod - floorf(tod);
    if (W.last_tt >= 0 && W.last_tt < 0.1f && tt >= 0.1f && !plat_getenv("BRW_WEATHER")) { /* a new day: in the dark, before sunrise */
        f32 r = rndf();
        W.day = r < 0.45f ? DAY_PLAIN : r < 0.75f ? DAY_SUNNY : DAY_CLOUDY;
        LOG("weather: a new day - %s", weather_name());
    }
    W.last_tt = tt;
    if (!W.test || plat_getenv("BRW_WEATHER")) { /* (tests: none unless asked for - the pictures stay as they were) */
        if (W.ev == WX_NONE) {
            if ((W.ev_wait -= dt) <= 0) {
                W.ev = W.nev++ % 2 || rndf() < 0.35f ? WX_STORM : WX_RAIN; /* (at least every other one a thunderstorm) */
                W.ev_left = 60.0f + rndf() * 240.0f;
                LOG("weather: %s for %.0f s", W.ev == WX_STORM ? "a storm" : "rain", W.ev_left);
            }
        } else if ((W.ev_left -= dt) <= 0) {
            W.ev = WX_NONE;
            W.ev_wait = 6.0f * 60.0f + rndf() * 12.0f * 60.0f;
            LOG("weather: clearing up (the next spell in %.0f s)", W.ev_wait);
        }
    }
    f32 r = dt / 15.0f; /* (a spell comes and goes over 15 s; a new day's light over 30) */
    ease(&W.k_rain, W.ev != WX_NONE, r);
    ease(&W.k_storm, W.ev == WX_STORM, r);
    ease(&W.k_sun, W.day == DAY_SUNNY && W.ev == WX_NONE, dt / 30.0f);
    ease(&W.k_cloud, MAX(W.day == DAY_CLOUDY ? 1.0f : 0.0f, W.ev != WX_NONE ? 1.0f : 0.0f), dt / 30.0f);
    W.fall += dt, W.rot += dt * (0.004f + 0.02f * W.k_storm);
    /* lightning: in a storm every 5-15 s a flash (twice, quickly), thunder 0.3-2.5 s after - the further, the softer */
    W.flash = MAX(0.0f, W.flash - dt * 2.5f);
    if (W.k_storm > 0.6f && (W.flash_wait -= dt) <= 0) {
        W.flash = 1.0f, W.flash_wait = 5.0f + rndf() * 10.0f;
        W.thunder_in = 0.3f + rndf() * 2.2f, W.thunder_vol = 1.0f - W.thunder_in / 3.2f;
    }
    if (W.thunder_in > 0 && (W.thunder_in -= dt) <= 0 && W.s_thunder)
        snd_play(W.s_thunder, (0.5f + 0.5f * W.thunder_vol) * MAX(0.4f, outdoors), 0.85f + rndf() * 0.3f, rndf() * 0.8f - 0.4f, 0);
    f32 vol = W.k_rain * (0.3f + 0.35f * W.k_storm) * outdoors; /* the rain's hiss */
    if (vol > 0.01f && W.s_rain) {
        if (W.ch_rain < 0 || !snd_playing(W.ch_rain)) W.ch_rain = snd_play(W.s_rain, vol, 1.0f, 0, 1);
        else snd_set(W.ch_rain, vol, 1.0f, 0);
    } else if (W.ch_rain >= 0) snd_stop(W.ch_rain), W.ch_rain = -1;
    g_atmos_cloud = W.k_cloud * (0.85f + 0.15f * W.k_rain);
    g_atmos_cloud_rot = W.rot;
    g_atmos_sun_k = (1.0f + 1.3f * W.k_sun) * (1.0f - 0.85f * W.k_cloud);
    g_atmos_sky_kind = outdoors <= 0.0f ? 0 : W.k_cloud > W.k_sun ? 2 : W.k_sun > 0.0f ? 1 : 0;
    g_atmos_sky_a = MAX(W.k_cloud, W.k_sun) * (W.k_cloud > W.k_sun ? 1.0f - W.k_sun : 1.0f - W.k_cloud);
    g_atmos_rain = W.k_rain * outdoors, g_atmos_storm = W.k_storm * outdoors;
    g_atmos_dusk_k = 1.0f - W.k_rain;
}

void weather_fog(u32 *fogc, f32 *fog0, f32 *fog1, f32 night) {
    if (!W.ok || W.out <= 0.0f) return;
    f32 o = W.out, day = (1.0f - night) * o, rn = W.k_rain * o, st = W.k_storm * o;
    day *= 1.0f - g_atmos_dusk_now; /* (the sunset's own colours) */
    *fogc = mix(*fogc, 0x9ee4f2, 0.8f * W.k_sun * day);   /* tropical: a clear turquoise haze (the sky's horizon) */
    *fogc = mix(*fogc, 0xb4bcc4, 0.85f * W.k_cloud * day); /* overcast: grey (the sky's horizon) */
    *fogc = mix(*fogc, 0xa4aeb8, rn); /* (the same as the fog bank's domes in atmos.c) */
    *fogc = mix(*fogc, 0x7a8490, st);
    *fog0 += (2.0f - *fog0) * rn; /* the rain closes in: thick fog, only what is near is seen */
    *fog1 += (MIN(*fog1, 200.0f) - *fog1) * rn;
    *fog1 += (MIN(*fog1, 140.0f) - *fog1) * st;
}

void weather_light(DayTime *d) {
    if (!W.ok || W.out <= 0.0f) return;
    f32 o = W.out, day = (1.0f - d->night) * o, rn = W.k_rain * o, st = W.k_storm * o;
    day *= 1.0f - 0.85f * g_atmos_dusk_now;
    if (W.k_sun > 0) { /* tropical: the sun climbs higher (it hangs over the island), the light a touch warm */
        f32 a = (d->tod - 0.25f) * 6.2831853f;
        Vec3 hi = v3_norm(v3(cosf(a) * 0.85f, sinf(a), 0.42f * (1.0f - 0.7f * W.k_sun)));
        d->sun = hi;
        d->tint = mix(d->tint, mix(d->tint, 0xfff4e0, 0.7f), W.k_sun * day);
    }
    d->tint = mix(d->tint, 0xb2bed0, 0.8f * W.k_cloud * day); /* overcast: blue-grey */
    d->tint = mix(d->tint, dim(mix(d->tint, 0xa8b4c8, 0.6f), 0.8f), rn);
    d->tint = dim(d->tint, 1.0f - 0.2f * st);
    if (W.flash > 0) { /* lightning: everything lit up, cold white (a flicker: bright, a dip, bright) */
        f32 f = W.flash > 0.75f ? 1.0f : W.flash > 0.6f ? 0.35f : W.flash;
        d->tint = mix(d->tint, 0xe8f0ff, f * o);
    }
}

void weather_draw(Vec3 eye) {
    if (!W.ok || !W.rain || W.k_rain * W.out < 0.03f) return;
    f32 k = W.k_rain * W.out, wind = 0.12f + 0.45f * W.k_storm, speed = 55.0f + 25.0f * W.k_storm;
    f32 off = fmodf(W.fall * speed, RAIN_H);
    r_depth_write(0);
    int n = k > 0.5f ? (W.k_storm > 0.5f ? 3 : 2) : 1; /* (heavier: the box again, a little turned and shifted - denser) */
    for (int i = 0; i < n; i++) {
        f32 c = cosf(i * 2.1f), sn = sinf(i * 2.1f), sh = (f32)i * 7.3f;
        for (int h = 0; h < 2; h++) { /* (falling: two boxes stacked, wrapped round as they go down) */
            f32 y = eye.y - 22.0f + RAIN_H - off - h * RAIN_H + fmodf(sh, RAIN_H);
            Mat4 m = {{c, 0, -sn, 0, wind * 0.8f, 1, wind * 0.5f, 0, sn, 0, c, 0, eye.x + sh * 0.3f, y, eye.z - sh * 0.2f, 1}};
            r_draw_model(W.rain, &m);
        }
    }
    r_depth_write(1);
}

f32 weather_rain(void) { return W.ok ? W.k_rain * W.out : 0.0f; }
const char *weather_name(void) {
    static const char *dn[3] = {"an ordinary day", "a tropical day", "an overcast day"};
    return W.ev == WX_STORM ? "a storm" : W.ev == WX_RAIN ? "rain" : dn[W.day];
}
