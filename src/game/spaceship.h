/* Round 53: the Ice Planet spaceship (menudata/singrace/line06, the flyer that stood in the space base). For sale on the
 * Ice Planet (builds.c, BUILD_SHIP, 18 gold); bought, a flying vehicle like the Octan helicopter (Parked.heli /
 * PlayerState.heli = 3, heli_fly - faster), Redbeard in the pilot's seat (the model's own pilot is cut out), the
 * mercenaries in the back, spaceship sounds. Parked on a heli pad it is saved like the helicopters. */
#ifndef BRW_SPACESHIP_H
#define BRW_SPACESHIP_H

#include "play.h"

#define SHIP_SPEED_MUL 1.8f /* x the helicopter's speed (and climb) */
#define SHIP_LASER_COOL 0.75f /* seconds between two shots */

void ship_init(Arena *a, const char *root);
/* fire: the fire button this frame - round 54: two orange laser bolts out ahead (endless, slow: SHIP_LASER_COOL) */
void ship_update(Play *p, int fire, f32 dt);
void ship_draw(const Play *p);                /* the ship for sale, the laser bolts */
void ship_draw_vehicle(const Mat4 *cm, int flying); /* the ship as a vehicle drawn with the car matrix cm */
Vec3 ship_seat(const Mat4 *cm);               /* Redbeard's feet (sitting) in the pilot's seat */
/* where the mercenaries sit (vehicle space: back = along -x for the first row, row = the next rows further back, side, up) */
void ship_ride(f32 *back, f32 *row, f32 *side, f32 *up, f32 *rise);
int ship_owned(const PlayerState *pl);
/* round 57: a laser bolt from somewhere else (the patrolling UFO: who 1 - it only hits spacebase_ufo_enemy people, never
 * cars); the ship's engine hum (the UFO's sound) */
void ship_bolt(Play *p, Vec3 from, Vec3 dir, int who);
const Sound *ship_hum(void);

#endif
