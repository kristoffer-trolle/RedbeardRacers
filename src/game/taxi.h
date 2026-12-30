/* Taxis: a few of the traffic cars (TrafficCar.taxi), yellow brick cars. Somebody on the pavement waves for one, it finds its way to
 * him by road (traffic_goto), he gets in on the back seat, it drives him to a shop and lets him out there. */
#ifndef BRW_TAXI_H
#define BRW_TAXI_H

#include "play.h"

void taxi_init(void);
void taxi_update(Play *p, f32 dt); /* before the people's own update */
void taxi_late(Play *p);           /* after the traffic's: the passengers in their seats */
void taxi_hijacked(Peds *ps, Traffic *t, const World *w, int ti, Vec3 out); /* Redbeard takes it: the passenger is put off at out */
int taxi_vis(void);
int taxi_riding(const Traffic *t); /* a traffic car that is a taxi with a passenger, -1: none */
int taxi_cam(const Play *p, Vec3 *eye, Vec3 *at); /* test: BRW_TAXICAM=1 waving, 3 riding */

#endif
