/* Arcade car: easy to drive, forgiving, no tyre simulation. */
#ifndef BRW_CAR_H
#define BRW_CAR_H

/* the freeze gun (round 38): an ice block for ICE_HOLD s, then it melts from the top down over ICE_MELT s and whoever
 * (or whatever car) was inside is gone */
#define ICE_HOLD 10.0f
#define ICE_MELT 3.0f

#include "../world/world.h"

typedef struct {
    Vec3 pos;      /* bottom-center of the car */
    f32 yaw;       /* heading around world up */
    f32 speed;     /* signed forward speed, units/s */
    f32 vy;        /* vertical speed */
    Vec3 up;       /* smoothed ground normal for visual tilt */
    int on_ground;
    f32 air_time;
    f32 ground_vy; /* vertical speed while following the ground: kept when leaving a ramp */
    int surf;
    f32 bump;     /* impact strength this frame (sound), reset by the game */
    int bump_car; /* the impact was another car */
    f32 boost, jump_boost; /* power-ups: speed / jump multipliers (0 = normal) */
    f32 pad_mul;           /* 19-12: a speed pad (boostpad.c): top speed / acceleration x this (0 = normal) */
    f32 scale;             /* giant power-up: the car grows too (0 = normal) */
    f32 stuck_t;           /* gas on, hardly moving, pressed against something: then a short push to get it free */
    int blocked;           /* set by the traffic when it pushed us this frame (another car in the way) */
    int nitro;             /* round 69: Octan's nitro turbo - top speed x NITRO_SPEED (set by the game each frame) */
    f32 k_speed, k_accel;  /* this car type's top speed / acceleration (x the standard; 0 = 1) - CarVis.k_*, set by the game */
} Car;

typedef struct {
    f32 throttle; /* -1..1 */
    f32 steer;    /* -1..1, positive = right */
    int brake, jump;
} CarInput;

void car_spawn(Car *c, const World *w, Vec3 pos, Vec3 fwd); /* drops onto the ground */
void car_update(Car *c, const World *w, const CarInput *in, f32 dt);
int car_hops(Car *c, Vec3 other); /* 1: he is in the air over another car standing at `other` (no bump); 2: he came down on its roof - and hops on */
Vec3 car_forward(const Car *c);
Mat4 car_matrix(const Car *c);

#endif
