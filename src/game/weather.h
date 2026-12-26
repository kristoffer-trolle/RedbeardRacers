/* 22-12: the weather. Every day (picked in the night, before sunrise) is an ordinary one, a sharp tropical one (a big sun high
 * over the island, clear sea-blue haze) or an overcast one (blue-grey light, clouds); now and then a spell of rain or a storm
 * (1-5 minutes, every 8-35 minutes: at least once an hour) - rain streaks round the camera, the far world in grey haze, and in
 * a storm harder rain on the wind, flashes of lightning that light up everything and thunder a moment after.
 * Its own random numbers (play_rnd stays as it was: the tests' sequences). Tests: BRW_WEATHER=sunny|cloudy|rain|storm. */
#ifndef BRW_WEATHER_H
#define BRW_WEATHER_H
#include "../core/arena.h"
#include "../core/vmath.h"
#include "atmos.h"

void weather_init(Arena *a, const char *root, int test);
void weather_update(f32 dt, f32 tod, f32 outdoors);           /* outdoors 0..1: under ground / in the dungeon / in space = 0 */
void weather_fog(u32 *fogc, f32 *fog0, f32 *fog1, f32 night); /* before the frame starts (night: last frame's) */
void weather_light(DayTime *d);                               /* the day's light, the clouds, the sun, the lightning */
void weather_draw(Vec3 eye);                                  /* the rain (after the world, before the tint) */
f32 weather_rain(void);                                       /* 0..1 how hard it rains (outdoors) */
const char *weather_name(void);                               /* (the log) */
#endif
