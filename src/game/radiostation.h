/* Radio Bricks' studio (16-12): the radio station in the pirate town (world: buildings.c radio_station). Radio Bricks
 * plays from the studio (inside and a little outside) and in every car. Smash the microphone or knock out the host, and the station
 * goes off the air: the car radios (and Robin Hood's) only hiss. After RS_BACK the studio is back - and from then on barricaded
 * (a grate over the door, planks over the windows: breakable too). */
#ifndef BRW_RADIOSTATION_H
#define BRW_RADIOSTATION_H

#include "play.h"

void radiost_lights(const World *w, Vec3 eye, f32 night, double now); /* the bulbs round the big sign (they run), light on the front */

#define RS_BACK 600.0f /* seconds off the air before the studio is back */

void radiost_init(World *w, Arena *a);          /* (at load: the static noise, the barricade hidden) */
int radiost_dead(void);                         /* off the air */
int radiost_pirate(void);                       /* 16-12: the pirate host was bought - pirate radio on the air */
int radiost_owns(const World *w, int brk);      /* one of the studio's props (they come back with the studio, not on their own) */
f32 radiost_volume(const World *w, Vec3 me);    /* how loud the studio's own radio is where he is (0: far / off the air) */
void radiost_update(Play *p, f32 dt, f32 radio_vol); /* radio_vol: how loud a radio would be (car, studio, Robin Hood's) - hiss then */

#endif
