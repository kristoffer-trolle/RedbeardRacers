/* Round 69: Octan's nitro turbo - the roar and the speed streaks (the car's x5 top speed is in car.c, the flames in combat.c). */
#ifndef BRW_NITRO_H
#define BRW_NITRO_H

#include "../core/base.h"
#include "../core/arena.h"

#define NITRO_HELI 2.4f /* the helicopter's top speed with nitro, times its own (the car's: car.c) */
#define NITRO_STREAK_FROM 80.0f /* speed where the streaks ("motion blur") start */

const void *nitro_sound(Arena *a);                   /* a jet-like roar, a seamless loop (a Sound) */
void nitro_streaks(int sw, int sh, f32 k, u32 frame); /* 2D: lines flying out from the middle of the screen (k 0..1) */

#endif
