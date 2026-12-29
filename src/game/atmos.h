/* Cheap atmosphere: a gradient sky dome with a moving sun / moon (follows the camera, drawn
 * without fog), soft blob shadows, and a day/night cycle: after the 3D scene the whole picture
 * is multiplied by a time-of-day colour (one screen quad), then lamp glows / headlights are drawn
 * on top so they shine in the dark. Fog colour = the hazy horizon. */
#ifndef BRW_ATMOS_H
#define BRW_ATMOS_H

#include "../core/arena.h"
#include "../core/vmath.h"

#define ATMOS_HAZE 0xc4d8e6 /* horizon / fog colour */
#define ATMOS_SPACE 0x141c3c /* round 54: the night sky's horizon / fog colour up by the Ice Planet */
#define ATMOS_SPACE_TINT 0x9aa4d8 /* ... and its light (always night there) */
#define DAY_LENGTH 180.0f   /* seconds for a whole day */

typedef struct {
    f32 tod;    /* 0 = midnight, 0.25 = sunrise, 0.5 = noon, 0.75 = sunset */
    u32 tint;   /* multiply colour for the scene (0xffffff at noon) */
    f32 night;  /* 0 by day .. 1 in the dark: lamps shine */
    f32 dusk_tod; /* tod with the day's number (atmos_dusk) */
    Vec3 sun;   /* direction towards the sun (below the horizon at night) */
} DayTime;

void atmos_init(Arena *a);
DayTime atmos_daytime(f32 tod);
f32 atmos_day_rate(f32 tod); /* tod per second: the day slow, the night quick, sunrise and sunset a bit quicker than the day */
/* space 0..1: the starry night of the Ice Planet fading in (altitude, atmos_space()) */
void atmos_sky(Vec3 eye, f32 radius, const DayTime *dt, f32 space);
/* 22-12: the weather's say in the sky (weather.c sets them each frame): the sun's size (1 = as always, tropical days bigger),
 * clouds 0..1 (overcast, rain), the clouds' turn (radians) */
extern f32 g_atmos_sun_k, g_atmos_cloud, g_atmos_cloud_rot;
extern int g_atmos_sky_kind; /* 0 the usual sky, 1 tropical, 2 overcast */
extern f32 g_atmos_sky_a;    /* how far it has faded in over the usual sky, 0..1 */
extern f32 g_atmos_rain, g_atmos_storm; /* the rain's / the thunderstorm's fog bank over the whole sky, 0..1 */
extern f32 g_atmos_dusk_now; /* this frame's haze (atmos_dusk_fog) */
extern f32 g_atmos_dusk_k;   /* the weather's say in the sunrise / sunset haze (rain: none) */
/* the sunrise's / sunset's coloured haze: 0..1, *kind 0 deep orange, 1 green and gold (they take turns); the fog closes in
 * with the horizon's colour towards `fwd` (brighter towards the sun) */
f32 atmos_dusk(f32 tod, int *kind);
void atmos_dusk_fog(f32 tod, Vec3 fwd, f32 outdoors, u32 *fogc, f32 *fog0, f32 *fog1);
void atmos_moonpath(Vec3 eye, const DayTime *dt, f32 sea_y, f32 k); /* 22-12: the moon's glittering path on the sea (after the tint) */
f32 atmos_space(Vec3 eye); /* 0 down on the island .. 1 up by the Ice Planet (fades between y 240 and 400) */
/* dark soft ellipse on the ground at p (y = ground), half sizes rx (sideways) / rz (along yaw) */
void atmos_shadow(Vec3 p, f32 yaw, f32 rx, f32 rz);
void atmos_glow(Vec3 p, f32 size, f32 strength); /* warm light blob (lamp bulb, headlight) */
void atmos_pool(Vec3 p, f32 r);                  /* pool of lamp light on the ground */
#include "../world/world.h"
void atmos_beam(const World *w, Vec3 car, Vec3 f, f32 k); /* 14-12: his own car's headlight cone, lying on the ground, k 0..1 */
void atmos_pool_dir(Vec3 p, Vec3 f, f32 rl, f32 rw); /* a stretched pool: rl along f, rw across (headlight beams) */
void atmos_glow_blue(Vec3 p, f32 size);
void atmos_glow_green(Vec3 p, f32 size);         /* the space base's green lights */
void atmos_pool_green(Vec3 p, f32 r);
/* round 58f: orange glow (additive, through fog and dark): queued, drawn by atmos_oglow_flush() after the screen tint;
 * k 0..1 strength, faded out towards range */
void atmos_oglow(Vec3 p, f32 size, f32 k, f32 range);
void atmos_oglow_line(Vec3 a, Vec3 b, f32 width, f32 k, f32 range);
void atmos_gglow(Vec3 p, f32 size, f32 k, f32 range); /* round 59: the same in neon green (Blacktron) */
void atmos_gglow_line(Vec3 a, Vec3 b, f32 width, f32 k, f32 range);
void atmos_rglow(Vec3 p, f32 size, f32 k, f32 range); /* 16-12: the same in red (Shadow Redbeard) */
void atmos_yglow(Vec3 p, f32 size, f32 k, f32 range); /* 19-12: the same in yellow (the islanders' chief and his lightning) */
void atmos_yglow_line(Vec3 a, Vec3 b, f32 width, f32 k, f32 range);
void atmos_wglow(Vec3 p, f32 size, f32 k, f32 range); /* white (Governor Broadside's car) */
void atmos_rpool(Vec3 p, f32 r);                      /* ... and his red light on the ground round him */
void atmos_bglow(Vec3 p, f32 size, f32 k, f32 range); /* blue (the king's car) */
void atmos_oglow_flush(void);

#endif
