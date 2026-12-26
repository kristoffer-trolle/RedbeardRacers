/* The army against the zombies: when there have been (nearly) as many zombies as there can be for fifteen minutes, two tanks with
 * soldiers come and hunt every one of them - the near ones and those that are only numbers (zombie.c) - and then go home. They leave
 * Redbeard alone. A tank that is lost is replaced after a while. (The military that comes for Redbeard himself: military.c.) */
#ifndef BRW_OUTBREAK_H
#define BRW_OUTBREAK_H

#include "play.h"
#include "zombie.h"

#define OUTBREAK_N (ZOMBIES_MAX - 5) /* this many zombies ... */
#define OUTBREAK_T 900.0f            /* ... for so many seconds */

f32 outbreak_clock(f32 t, int zombies, f32 dt); /* the seconds counted so far: up while there are enough, down (twice as fast) while not */
void outbreak_init(void);
void outbreak_update(Play *p, f32 dt);
void outbreak_tank_lost(TrafficCar *tc); /* one of its tanks (TrafficCar.tank 2, 3) blew up or was taken: an ordinary car's slot again */

#endif
