/* The Octan helicopter: the Octan man turns Redbeard's car into a helicopter (a rotor on the roof, a tail boom)
 * that flies anywhere; landed at the station it is turned back into a car for free. */
#ifndef BRW_HELI_H
#define BRW_HELI_H

#include "car.h"

typedef struct {
    struct Model *frame;  /* mast + tail boom (fixed to the car) */
    struct Model *blades; /* main rotor (spins about the mast) */
    struct Model *tail;   /* tail rotor (spins about the car's side axis) */
} HeliModels;

void heli_init(HeliModels *h, Arena *a);
/* the rotor's sound: a deep "tuk-tuk-tuk" loop made right here (no data file), loops seamlessly (play with loop = 1) */
const void *heli_sound(Arena *a); /* (a const Sound *; see audio.h) */
/* flying: throttle/steer like the car, up/down = climb/descend (held); stays above the sea */
void heli_fly(Car *c, const World *w, f32 throttle, f32 steer, int up, int down, f32 smul, f32 dt); /* smul: x the speed (the spaceship) */
/* draws rotor + boom on a car drawn with matrix cm; spin = rotor angle (radians) */
void heli_draw(const HeliModels *h, const Mat4 *cm, f32 spin);

#endif
