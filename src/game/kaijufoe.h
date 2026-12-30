/* Those who fight the Brickosaurus (kaiju.c): about once a minute a police car or a tank (in turn, one at a time) drives up to it by road.
 * The two officers get out and shoot; the tank stands off and shells it. Everybody else with a gun shoots at it too (peds.c, Peds.giant_*).
 * Both vehicles are traffic cars: the police car TrafficCar.resc 3, the tank TrafficCar.tank 4. */
#ifndef BRW_KAIJUFOE_H
#define BRW_KAIJUFOE_H

#include "play.h"

#define KFOE_EVERY 60.0f
#define KFOE_TANK 4
#define KFOE_POLICE 3
#define KFOE_SHELL 12 /* what a shell of the tank's does to it */

void kaijufoe_init(void);
void kaijufoe_update(Play *p, f32 dt, int on, Vec3 at); /* on: it is ashore, at `at` */
int kaijufoe_car(const Traffic *t);     /* the vehicle after it now: its index, or -1 */
void kaijufoe_lost(TrafficCar *c);      /* blown up, thrown or taken: an ordinary car's slot again */

#endif
